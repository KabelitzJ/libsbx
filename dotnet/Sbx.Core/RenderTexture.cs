using System;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /** Declaration order matches interop::render_texture_create's format argument. */
  public enum RenderTextureFormat
  {
    Rgba8 = 0,
    Rgba16F = 1,
  }

  /**
   * A texture a Camera draws into (Camera.TargetTexture), usable anywhere a Texture is: a Material, a Decal, a canvas image.
   * One made with new must be released once unused; one from Load is a shared asset and must not be.
   */
  public sealed class RenderTexture : Texture, Managed.INativeHandle, IDisposable
  {
    private bool _released;

    ulong Managed.INativeHandle.Handle => UUID;

    internal RenderTexture(ulong uuid) : base(uuid)
    {
    }

    public RenderTexture(int width, int height, RenderTextureFormat format = RenderTextureFormat.Rgba8) : base(Create(width, height, format))
    {
    }

    public static object? FromHandle(ulong handle) => handle != 0 ? new RenderTexture(handle) : null;

    /** A .rendertexture asset, by its path relative to the assets folder. */
    public static RenderTexture? Load(string path)
    {
      ulong uuid;

      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { uuid = InternalCalls.RenderTexture_Load(pathUtf8.View); }

      return uuid != 0 ? new RenderTexture(uuid) : null;
    }

    /** Frees the GPU image. Only for one made with new. */
    public void Release()
    {
      if (_released)
      {
        return;
      }

      unsafe { InternalCalls.Texture_Release(UUID); }

      _released = true;
    }

    public void Dispose() => Release();

    private static ulong Create(int width, int height, RenderTextureFormat format)
    {
      unsafe { return InternalCalls.RenderTexture_Create((uint)width, (uint)height, (uint)format); }
    }

  } // class RenderTexture

} // namespace Sbx.Core
