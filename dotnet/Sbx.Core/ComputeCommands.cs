using System;

namespace Sbx.Core
{

  /// <summary>
  /// Records compute dispatches and submits them together.
  /// Each Dispatch captures the shader's parameters at that moment.
  /// Keep used buffers and textures alive until the work is complete.
  /// Disposing without submitting discards the work.
  /// </summary>
  public sealed class ComputeCommands : IDisposable
  {
    private ulong _id;

    private bool _submitted;

    /// <summary>Creates an empty command list.</summary>
    /// <exception cref="System.InvalidOperationException">The list cannot be created.</exception>
    public ComputeCommands()
    {
      unsafe { _id = InternalCalls.ComputeCommands_Begin(); }
    }

    /// <summary>
    /// True once a SubmitAsync'd list has finished on the GPU.
    /// Never blocks.
    /// </summary>
    public bool IsComplete
    {
      get
      {
        if (_id == 0)
        {
          return true;
        }

        unsafe { return _submitted && InternalCalls.ComputeCommands_IsComplete(_id); }
      }
    }

    /// <summary>
    /// Records one dispatch.
    /// It sees the writes of earlier ones.
    /// </summary>
    /// <param name="shader">The shader with its parameters set.</param>
    /// <param name="groupsX">Thread groups in X.</param>
    /// <param name="groupsY">Thread groups in Y.</param>
    /// <param name="groupsZ">Thread groups in Z.</param>
    /// <exception cref="System.InvalidOperationException">Already submitted, or the dispatch failed.</exception>
    /// <exception cref="System.ObjectDisposedException">The list or a used object was disposed.</exception>
    public void Dispatch(ComputeShader shader, int groupsX, int groupsY, int groupsZ)
    {
      if (_submitted)
      {
        throw new InvalidOperationException("ComputeCommands was already submitted");
      }

      bool ok;

      unsafe { ok = InternalCalls.ComputeCommands_Dispatch(Id, shader.Id, (uint)groupsX, (uint)groupsY, (uint)groupsZ); }

      if (!ok)
      {
        throw new InvalidOperationException($"ComputeCommands.Dispatch of '{shader.Path}' failed, see the log");
      }
    }

    /// <summary>
    /// Submits and blocks until the GPU finishes.
    /// The list cannot be reused.
    /// </summary>
    /// <exception cref="System.InvalidOperationException">Already submitted, or submitting failed.</exception>
    /// <exception cref="System.ObjectDisposedException">The list or a used object was disposed.</exception>
    public void Submit()
    {
      SubmitImpl(true);

      _id = 0;
    }

    /// <summary>
    /// Submits without waiting, poll IsComplete before reading results.
    /// Frames rendered afterwards wait for it on the GPU.
    /// </summary>
    /// <exception cref="System.InvalidOperationException">Already submitted, or submitting failed.</exception>
    /// <exception cref="System.ObjectDisposedException">The list or a used object was disposed.</exception>
    public void SubmitAsync()
    {
      SubmitImpl(false);
    }

    private void SubmitImpl(bool wait)
    {
      if (_submitted)
      {
        throw new InvalidOperationException("ComputeCommands was already submitted");
      }

      bool ok;

      unsafe { ok = InternalCalls.ComputeCommands_Submit(Id, wait); }

      _submitted = true;

      if (!ok)
      {
        throw new InvalidOperationException("ComputeCommands.Submit failed, see the log");
      }
    }

    /// <summary>Releases the list, waiting first if it is still running.</summary>
    public void Dispose()
    {
      if (_id == 0)
      {
        return;
      }

      unsafe { InternalCalls.ComputeCommands_Release(_id); }

      _id = 0;
    }

    private ulong Id => _id != 0 ? _id : throw new ObjectDisposedException(nameof(ComputeCommands), "already submitted or disposed");

  } // class ComputeCommands

} // namespace Sbx.Core
