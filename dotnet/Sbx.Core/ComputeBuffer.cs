using System;

namespace Sbx.Core
{

  /// <summary>Which way data moves through a compute buffer.</summary>
  public enum ComputeBufferAccess
  {
    /// <summary>Written by the script (SetData), read by shaders.</summary>
    Upload = 0,
    /// <summary>Written by shaders, read back by the script (GetData) after ComputeCommands.Submit.</summary>
    Readback = 1,
  }

  /// <summary>
  /// A GPU buffer of T for a compute shader, bound to a pointer field of its push_data (`my_struct* items;`) via ComputeShader.SetBuffer.
  /// T's size must equal the Slang struct's stride: checked when binding.
  /// Owns GPU memory, so Dispose it (or use `using`); there's no finalizer, since native compute calls assume the script thread.
  /// </summary>
  /// <typeparam name="T">Element type, its size must equal the Slang struct's stride.</typeparam>
  public sealed class ComputeBuffer<T> : IDisposable where T : unmanaged
  {
    private ulong _id;

    internal ulong Id => _id != 0 ? _id : throw new ObjectDisposedException(nameof(ComputeBuffer<T>));

    /// <summary>Number of elements.</summary>
    public int Count { get; }

    /// <summary>Which way data moves.</summary>
    public ComputeBufferAccess Access { get; }

    /// <summary>
    /// Creates the buffer.
    /// A count of 0 still allocates one element so there is an address to bind.
    /// </summary>
    /// <param name="count">Number of elements.</param>
    /// <param name="access">Which way data moves.</param>
    /// <exception cref="System.InvalidOperationException">The GPU buffer cannot be created.</exception>
    public unsafe ComputeBuffer(int count, ComputeBufferAccess access = ComputeBufferAccess.Upload)
    {
      _id = InternalCalls.ComputeBuffer_Create(count, sizeof(T), (uint)access);

      if (_id == 0)
      {
        throw new InvalidOperationException($"Failed to create ComputeBuffer<{typeof(T).Name}> with {count} elements, see the log");
      }

      Count = count;
      Access = access;
    }

    /// <summary>Copies elements into the buffer.</summary>
    /// <param name="data">The elements.</param>
    /// <exception cref="System.ArgumentException">More elements than the buffer holds.</exception>
    /// <exception cref="System.InvalidOperationException">The copy failed.</exception>
    /// <exception cref="System.ObjectDisposedException">The buffer was disposed.</exception>
    public unsafe void SetData(ReadOnlySpan<T> data)
    {
      if (data.Length > Count)
      {
        throw new ArgumentException($"{data.Length} elements exceed the buffer's {Count}", nameof(data));
      }

      fixed (T* ptr = data)
      {
        if (!InternalCalls.ComputeBuffer_SetData(Id, ptr, data.Length * sizeof(T)))
        {
          throw new InvalidOperationException("ComputeBuffer.SetData failed, see the log");
        }
      }
    }

    /// <summary>Copies the buffer's contents back, for Readback buffers after the commands finished.</summary>
    /// <param name="destination">Receives the elements.</param>
    /// <exception cref="System.ArgumentException">The destination is larger than the buffer.</exception>
    /// <exception cref="System.InvalidOperationException">Not a Readback buffer, or the copy failed.</exception>
    /// <exception cref="System.ObjectDisposedException">The buffer was disposed.</exception>
    public unsafe void GetData(Span<T> destination)
    {
      if (Access != ComputeBufferAccess.Readback)
      {
        throw new InvalidOperationException("GetData needs a buffer created with ComputeBufferAccess.Readback");
      }

      if (destination.Length > Count)
      {
        throw new ArgumentException($"{destination.Length} elements exceed the buffer's {Count}", nameof(destination));
      }

      fixed (T* ptr = destination)
      {
        if (!InternalCalls.ComputeBuffer_GetData(Id, ptr, destination.Length * sizeof(T)))
        {
          throw new InvalidOperationException("ComputeBuffer.GetData failed, see the log");
        }
      }
    }

    /// <summary>Frees the GPU memory.</summary>
    public void Dispose()
    {
      if (_id == 0)
      {
        return;
      }

      unsafe { InternalCalls.ComputeBuffer_Release(_id); }

      _id = 0;
    }

  } // class ComputeBuffer

} // namespace Sbx.Core
