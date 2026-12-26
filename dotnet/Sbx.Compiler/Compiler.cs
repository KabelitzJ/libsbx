using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection.PortableExecutable;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.Emit;
using Microsoft.CodeAnalysis.Text;

using Sbx.Managed.Interop;

namespace Sbx.Compiler
{

  /// <summary>
  /// In-process Roslyn compilation, invoked from C++ via the same hostfxr
  /// load_assembly_and_get_function_pointer bootstrap runtime::initialize_managed() already uses
  /// for Sbx.Managed.Host.Initialize — see runtime::compile_scripts. Kept as its own component
  /// (not folded into Sbx.Managed) so the Roslyn dependency only ever loads when scripts actually
  /// need compiling.
  /// </summary>
  public static class Compiler
  {

    [UnmanagedCallersOnly]
    private static unsafe Bool32 Compile(
      NativeString* sourcePaths, int sourceCount,
      NativeString* referencePaths, int referenceCount,
      NativeString outputPath,
      Bool32 isDebug,
      delegate*<Bool32, NativeString, int, int, NativeString, void> onDiagnostic)
    {
      try
      {
        bool debug = isDebug;
        var parseOptions = debug ? CSharpParseOptions.Default.WithPreprocessorSymbols("DEBUG") : CSharpParseOptions.Default;
        var trees = new SyntaxTree[sourceCount];

        for (var i = 0; i < sourceCount; i++)
        {
          // Symbols need the full path and the file's own bytes, or a debugger won't accept the source as matching.
          var path = Path.GetFullPath(sourcePaths[i].ToString());
          using var file = File.OpenRead(path);
          trees[i] = CSharpSyntaxTree.ParseText(SourceText.From(file), parseOptions, path);
        }

        // Caller-supplied references (Sbx.Core.dll) plus the installed shared framework's own
        // managed assemblies — resolves off whatever runtime is already hosting this process, no
        // dependency on a separately-installed Microsoft.NETCore.App.Ref pack. The runtime directory
        // also holds native DLLs (coreclr.dll, clrjit.dll, *.Native.dll, …) that carry no managed
        // metadata; feeding those to Roslyn produces error CS0009 and fails the compilation, so skip
        // anything without a managed PE header.
        var frameworkDlls = Directory.GetFiles(System.Runtime.InteropServices.RuntimeEnvironment.GetRuntimeDirectory(), "*.dll");
        var references = new List<MetadataReference>(referenceCount + frameworkDlls.Length);

        for (var i = 0; i < referenceCount; i++)
        {
          references.Add(MetadataReference.CreateFromFile(referencePaths[i].ToString()));
        }

        foreach (var dll in frameworkDlls)
        {
          if (IsManagedAssembly(dll))
          {
            references.Add(MetadataReference.CreateFromFile(dll));
          }
        }

        // Debug also keeps the JIT from optimizing the scripts.
        var options = new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, optimizationLevel: debug ? OptimizationLevel.Debug : OptimizationLevel.Release, nullableContextOptions: NullableContextOptions.Annotations);
        var compilation = CSharpCompilation.Create("Game", trees, references, options);

        var outPath = outputPath.ToString();
        EmitResult result;

        // The assembly is loaded from memory, so the symbols go inside it instead of a .pdb file beside it.
        var emitOptions = debug ? new EmitOptions(debugInformationFormat: DebugInformationFormat.Embedded) : null;

        using (var stream = File.Create(outPath))
        {
          result = compilation.Emit(stream, options: emitOptions);
        }

        foreach (var diagnostic in result.Diagnostics)
        {
          if (diagnostic.Severity < DiagnosticSeverity.Warning)
            continue;

          var span = diagnostic.Location.GetLineSpan();

          using NativeString file = (NativeString)(span.Path ?? string.Empty);
          using NativeString message = (NativeString)diagnostic.GetMessage();

          onDiagnostic(diagnostic.Severity == DiagnosticSeverity.Error, file, span.StartLinePosition.Line + 1, span.StartLinePosition.Character + 1, message);
        }

        if (!result.Success && File.Exists(outPath))
        {
          // Never leave a broken/partial DLL in place of a previously-good one.
          File.Delete(outPath);
        }

        return result.Success;
      }
      catch (Exception exception)
      {
        using NativeString file = (NativeString)string.Empty;
        using NativeString message = (NativeString)exception.ToString();

        onDiagnostic(true, file, 0, 0, message);

        return false;
      }
    }

    // A .dll in the runtime directory is only a valid Roslyn reference if it actually carries a
    // managed PE header; the native runtime DLLs do not. Anything that fails to open as a PE image
    // is treated as non-managed and skipped.
    private static bool IsManagedAssembly(string path)
    {
      try
      {
        using var stream = File.OpenRead(path);
        using var peReader = new PEReader(stream);

        return peReader.HasMetadata && peReader.PEHeaders.CorHeader != null;
      }
      catch
      {
        return false;
      }
    }

  }

} // namespace Sbx.Compiler
