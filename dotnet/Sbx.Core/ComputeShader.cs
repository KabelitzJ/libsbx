using System;

using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>
  /// A compute shader from a project relative .slang file with a compute_main entry point and a push_data constant buffer.
  /// Parameters are set by push_data field name and type checked against it.
  /// Every field except samplers must be set before the first Dispatch, and values persist across dispatches.
  /// </summary>
  public sealed class ComputeShader : IDisposable
  {

    // Matches graphics::shader_compiler::push_constant_field::kind.
    private enum ValueKind : uint
    {
      Float = 0,
      Int = 1,
      UInt = 2,
      Float2 = 3,
      Float3 = 4,
      Float4 = 5,
    }

    private ulong _id;

    internal ulong Id => _id != 0 ? _id : throw new ObjectDisposedException(nameof(ComputeShader));

    /// <summary>The shader's path.</summary>
    public string Path { get; }

    private ComputeShader(ulong id, string path)
    {
      _id = id;
      Path = path;
    }

    /// <summary>Compiles and reflects a shader.</summary>
    /// <param name="path">Path relative to the assets directory.</param>
    /// <returns>The shader, or null if it is missing or does not compile, see the log.</returns>
    public static ComputeShader? Load(string path)
    {
      ulong id;

      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { id = InternalCalls.ComputeShader_Load(pathUtf8.View); }

      return id != 0 ? new ComputeShader(id, path) : null;
    }

    /// <summary>Sets a float field.</summary>
    /// <param name="name">Field name.</param>
    /// <param name="value">The new value.</param>
    /// <exception cref="System.ArgumentException">Unknown field or wrong type.</exception>
    /// <exception cref="System.ObjectDisposedException">The shader was disposed.</exception>
    public unsafe void SetFloat(string name, float value) => SetValue(name, ValueKind.Float, &value);

    /// <summary>Sets an int field.</summary>
    /// <param name="name">Field name.</param>
    /// <param name="value">The new value.</param>
    /// <exception cref="System.ArgumentException">Unknown field or wrong type.</exception>
    /// <exception cref="System.ObjectDisposedException">The shader was disposed.</exception>
    public unsafe void SetInt(string name, int value) => SetValue(name, ValueKind.Int, &value);

    /// <summary>Sets a uint field.</summary>
    /// <param name="name">Field name.</param>
    /// <param name="value">The new value.</param>
    /// <exception cref="System.ArgumentException">Unknown field or wrong type.</exception>
    /// <exception cref="System.ObjectDisposedException">The shader was disposed.</exception>
    public unsafe void SetUInt(string name, uint value) => SetValue(name, ValueKind.UInt, &value);

    /// <summary>Sets a float2 field.</summary>
    /// <param name="name">Field name.</param>
    /// <param name="value">The new value.</param>
    /// <exception cref="System.ArgumentException">Unknown field or wrong type.</exception>
    /// <exception cref="System.ObjectDisposedException">The shader was disposed.</exception>
    public unsafe void SetVector2(string name, Vector2 value) => SetValue(name, ValueKind.Float2, &value);

    /// <summary>Sets a float3 field.</summary>
    /// <param name="name">Field name.</param>
    /// <param name="value">The new value.</param>
    /// <exception cref="System.ArgumentException">Unknown field or wrong type.</exception>
    /// <exception cref="System.ObjectDisposedException">The shader was disposed.</exception>
    public unsafe void SetVector3(string name, Vector3 value) => SetValue(name, ValueKind.Float3, &value);

    /// <summary>Sets a float4 field.</summary>
    /// <param name="name">Field name.</param>
    /// <param name="value">The new value.</param>
    /// <exception cref="System.ArgumentException">Unknown field or wrong type.</exception>
    /// <exception cref="System.ObjectDisposedException">The shader was disposed.</exception>
    public unsafe void SetColor(string name, Color value) => SetValue(name, ValueKind.Float4, &value);

    /// <summary>
    /// Sets a sampled_texture field.
    /// For loaded textures wait for IsResident.
    /// </summary>
    /// <param name="name">Field name.</param>
    /// <param name="texture">The texture.</param>
    /// <exception cref="System.ArgumentException">Unknown field or wrong type.</exception>
    /// <exception cref="System.ObjectDisposedException">The shader was disposed.</exception>
    public void SetTexture(string name, Texture texture) => SetTextureImpl(name, texture, false);

    /// <summary>Sets a storage_texture field to a texture from CreateStorageImage.</summary>
    /// <param name="name">Field name.</param>
    /// <param name="texture">The texture.</param>
    /// <exception cref="System.ArgumentException">Unknown field or wrong type.</exception>
    /// <exception cref="System.ObjectDisposedException">The shader was disposed.</exception>
    public void SetStorageTexture(string name, Texture2D texture) => SetTextureImpl(name, texture, true);

    /// <summary>Binds a buffer to a pointer field.</summary>
    /// <typeparam name="T">Element type.</typeparam>
    /// <param name="name">Field name.</param>
    /// <param name="buffer">The buffer.</param>
    /// <exception cref="System.ArgumentException">Unknown field or the element size differs from the stride.</exception>
    /// <exception cref="System.ObjectDisposedException">The shader was disposed.</exception>
    public void SetBuffer<T>(string name, ComputeBuffer<T> buffer) where T : unmanaged
    {
      bool ok;

      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { ok = InternalCalls.ComputeShader_SetBuffer(Id, nameUtf8.View, buffer.Id); }

      ThrowIfFailed(ok, name);
    }

    /// <summary>Frees the shader.</summary>
    public void Dispose()
    {
      if (_id == 0)
      {
        return;
      }

      unsafe { InternalCalls.ComputeShader_Release(_id); }

      _id = 0;
    }

    private unsafe void SetValue(string name, ValueKind kind, void* value)
    {
      bool ok;

      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      ok = InternalCalls.ComputeShader_SetValue(Id, nameUtf8.View, (uint)kind, value);

      ThrowIfFailed(ok, name);
    }

    private void SetTextureImpl(string name, Texture texture, bool storage)
    {
      bool ok;

      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { ok = InternalCalls.ComputeShader_SetTexture(Id, nameUtf8.View, texture.UUID, storage); }

      ThrowIfFailed(ok, name);
    }

    private void ThrowIfFailed(bool ok, string name)
    {
      if (!ok)
      {
        throw new ArgumentException($"ComputeShader '{Path}': could not set '{name}', see the log", nameof(name));
      }
    }

  } // class ComputeShader

} // namespace Sbx.Core
