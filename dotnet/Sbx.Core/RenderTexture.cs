using System;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>Pixel format of a render texture.</summary>
  public enum RenderTextureFormat
  {
    /// <summary>Eight bits per channel.</summary>
    Rgba8 = 0,
    /// <summary>16 bit floats per channel.</summary>
    Rgba16F = 1,
  }

  /// <summary>
  /// A texture a Camera draws into (Camera.TargetTexture), usable anywhere a Texture is: a Material, a Decal, a canvas image.
  /// One made with new must be released once unused; one from Load is a shared asset and must not be.
  /// </summary>
  public sealed class RenderTexture : Texture, Managed.INativeHandle, IDisposable
  {
    private bool _released;

    ulong Managed.INativeHandle.Handle => UUID;

    internal RenderTexture(ulong uuid) : base(uuid)
    {
    }

    /// <summary>
    /// Creates a render texture.
    /// Release it when unused.
    /// </summary>
    /// <param name="width">Width in pixels.</param>
    /// <param name="height">Height in pixels.</param>
    /// <param name="format">Pixel format.</param>
    public RenderTexture(int width, int height, RenderTextureFormat format = RenderTextureFormat.Rgba8) : base(Create(width, height, format))
    {
    }

    /// <summary>Used by the engine to restore a reference from a stored id.</summary>
    /// <param name="handle">The id.</param>
    /// <returns>The texture, or null for 0.</returns>
    public static object? FromHandle(ulong handle) => handle != 0 ? new RenderTexture(handle) : null;

    /// <summary>Loads a .rendertexture asset.</summary>
    /// <param name="path">Path relative to the assets directory.</param>
    /// <returns>The texture, or null if it cannot be loaded.</returns>
    public static RenderTexture? Load(string path)
    {
      ulong uuid;

      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { uuid = InternalCalls.RenderTexture_Load(pathUtf8.View); }

      return uuid != 0 ? new RenderTexture(uuid) : null;
    }

    /// <summary>
    /// Frees the GPU image.
    /// Only for one made with new.
    /// </summary>
    public void Release()
    {
      if (_released)
      {
        return;
      }

      unsafe { InternalCalls.Texture_Release(UUID); }

      _released = true;
    }

    /// <summary>Same as Release.</summary>
    public void Dispose() => Release();

    private static ulong Create(int width, int height, RenderTextureFormat format)
    {
      unsafe { return InternalCalls.RenderTexture_Create((uint)width, (uint)height, (uint)format); }
    }

  } // class RenderTexture

} // namespace Sbx.Core
