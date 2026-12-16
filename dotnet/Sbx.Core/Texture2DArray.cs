using System;

namespace Sbx.Core
{

  /// <summary>
  /// A 2D texture array: one GPU image with a layer per texture, every layer the same size, format and mip count.
  /// Shaders sample it from texture_arrays[] with float3(uv, layer): each layer keeps its own mips and repeat wrap, unlike an atlas.
  /// Built from loaded textures (Create), copied on the GPU at the next upload: keep the layers alive until IsResident.
  /// Load every layer with the same TextureFormat.
  /// </summary>
  public sealed class Texture2DArray : Managed.INativeHandle, IDisposable
  {
    private readonly ulong _uuid;
    private bool _disposed;

    /// <summary>The array's id.</summary>
    public ulong UUID => _uuid;

    ulong Managed.INativeHandle.Handle => _uuid;

    internal Texture2DArray(ulong uuid)
    {
      _uuid = uuid;
    }

    /// <summary>Used by the engine to restore a reference from a stored id.</summary>
    /// <param name="handle">The id.</param>
    /// <returns>The array, or null for 0.</returns>
    public static object? FromHandle(ulong handle) => handle != 0 ? new Texture2DArray(handle) : null;

    /// <summary>
    /// An array of layers, layer i = layers[i].
    /// Every layer must be resident and exactly width x height, with the same format and mip count; otherwise null, and the engine log says which layer doesn't fit.
    /// </summary>
    /// <param name="layers">One texture per layer, in order.</param>
    /// <param name="width">Width in pixels.</param>
    /// <param name="height">Height in pixels.</param>
    /// <returns>The array, or null if a layer does not fit, see the log.</returns>
    public static Texture2DArray? Create(Texture2D[] layers, int width, int height)
    {
      if (layers.Length == 0 || width <= 0 || height <= 0)
      {
        return null;
      }

      var uuids = new ulong[layers.Length];

      for (var i = 0; i < layers.Length; i++)
      {
        uuids[i] = layers[i].UUID;
      }

      ulong uuid;

      unsafe
      {
        fixed (ulong* ptr = uuids)
        {
          uuid = InternalCalls.Texture2DArray_Create(ptr, (uint)uuids.Length, (uint)width, (uint)height);
        }
      }

      return uuid != 0 ? new Texture2DArray(uuid) : null;
    }

    /// <summary>Whether the layers have been copied in on the GPU; only then bind it to a material.</summary>
    public bool IsResident
    {
      get { unsafe { return InternalCalls.Texture2DArray_IsResident(_uuid); } }
    }

    /// <summary>Frees the array's GPU image and bindless slot (not its layers).</summary>
    public void Dispose()
    {
      if (_disposed)
      {
        return;
      }

      unsafe { InternalCalls.Texture2DArray_Release(_uuid); }

      _disposed = true;
    }

  } // class Texture2DArray

} // namespace Sbx.Core
