using System;
using System.Linq;
using System.Runtime.InteropServices;
using System.Reflection;

namespace Sbx.Managed.Interop
{

  using static Host;

  [StructLayout(LayoutKind.Sequential, Pack = 1)]
  public readonly struct InternalCall
  {
    private readonly IntPtr m_NamePtr;
    public readonly IntPtr NativeFunctionPtr;
    private readonly IntPtr m_SignaturePtr;

    public string? Name => Marshal.PtrToStringAuto(m_NamePtr);
    public string? Signature => Marshal.PtrToStringAuto(m_SignaturePtr);
  }

  internal static class InternalCallsManager
  {
    // Mirrors scripting::abi_code in libsbx/scripting/internal_call.hpp; both sides must stay in step.
    private static string? AbiCode(Type type)
    {
      if (type == typeof(void)) return "v";
      if (type.IsPointer || type == typeof(IntPtr) || type == typeof(UIntPtr)) return "ptr";
      if (type.IsEnum) return AbiCode(Enum.GetUnderlyingType(type));
      // Runtime marshalling passes bool as a 4-byte BOOL.
      if (type == typeof(bool) || type == typeof(Bool32)) return "u32";
      if (type == typeof(Utf8View)) return "utf8view";
      if (type == typeof(Utf8Buffer)) return "utf8buffer";
      if (type == typeof(ReflectionType)) return "type";
      if (type.IsGenericType && type.GetGenericTypeDefinition() == typeof(NativeInstance<>)) return "obj";
      if (type == typeof(sbyte)) return "i8";
      if (type == typeof(byte)) return "u8";
      if (type == typeof(short)) return "i16";
      if (type == typeof(ushort)) return "u16";
      if (type == typeof(int)) return "i32";
      if (type == typeof(uint)) return "u32";
      if (type == typeof(long)) return "i64";
      if (type == typeof(ulong)) return "u64";
      if (type == typeof(float)) return "f32";
      if (type == typeof(double)) return "f64";
      return null;
    }

    private static string? Signature(Type functionPointer)
    {
      var result = AbiCode(functionPointer.GetFunctionPointerReturnType());

      if (result == null)
      {
        return null;
      }

      var parameters = functionPointer.GetFunctionPointerParameterTypes().Select(AbiCode).ToArray();

      if (parameters.Any(code => code == null))
      {
        return null;
      }

      return $"{result}({string.Join(",", parameters)})";
    }

    [UnmanagedCallersOnly]
    internal static void SetInternalCalls(IntPtr InInternalCalls, int InLength)
    {
      var internalCalls = new NativeArray<InternalCall>(InInternalCalls, IntPtr.Zero, InLength);

      try
      {
        for (int i = 0; i < internalCalls.Length; i++)
        {
          var internalCall = internalCalls[i];
          var name = internalCall.Name;

          if (name == null)
          {
            LogMessage($"Cannot register internal at index '{i}' call with null name!", MessageLevel.Error);
            continue;
          }

          var fieldNameStart = name.IndexOf('+');
          var fieldNameEnd = name.IndexOf(",", fieldNameStart, StringComparison.CurrentCulture);
          var fieldName = name.Substring(fieldNameStart + 1, fieldNameEnd - fieldNameStart - 1);
          var containingTypeName = name.Remove(fieldNameStart, fieldNameEnd - fieldNameStart);

          var type = TypeInterface.FindType(containingTypeName);

          if (type == null)
          {
            LogMessage($"Cannot register internal call '{name}', failed to type '{containingTypeName}'.", MessageLevel.Error);
            continue;
          }

          var bindingFlags = BindingFlags.Static | BindingFlags.NonPublic;
          var field = type.GetFields(bindingFlags).FirstOrDefault(field => field.Name == fieldName);

          if (field == null)
          {
            LogMessage($"Cannot register internal '{name}', failed to find it in type '{containingTypeName}'", MessageLevel.Error);
            continue;
          }

          if (!field.FieldType.IsFunctionPointer)
          {
            LogMessage($"Field '{name}' is not a function pointer type!", MessageLevel.Error);
            continue;
          }

          // Left unbound on mismatch: the call fails at its first use instead of handing the native side arguments it misreads.
          var managedSignature = Signature(field.FieldType);

          if (managedSignature == null || managedSignature != internalCall.Signature)
          {
            LogMessage($"Cannot register internal call '{name}': native signature '{internalCall.Signature}' does not match managed signature '{managedSignature ?? "unsupported type"}'", MessageLevel.Error);
            continue;
          }

          field.SetValue(null, internalCall.NativeFunctionPtr);
        }
      }
      catch (Exception ex)
      {
        HandleException(ex);
      }
    }
  }

} // namespace Sbx.Managed.Interop