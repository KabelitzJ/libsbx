using System;

using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>Pixel format of a texture.</summary>
  public enum TextureFormat
  {
    /// <summary>Eight bits per channel, linear.</summary>
    Rgba8Unorm = 0,
    /// <summary>One 32 bit float channel.</summary>
    R32Float = 1,
    /// <summary>One 8 bit channel.</summary>
    R8 = 2,
    /// <summary>
    /// Eight bits per channel, sRGB.
    /// Load only.
    /// </summary>
    Rgba8Srgb = 3,
  }

  /// <summary>
  /// A texture on the GPU.
  /// Dispose textures from CreateStorageImage, never loaded shared ones.
  /// </summary>
  public sealed class Texture2D : Texture, Managed.INativeHandle, IDisposable
  {
    private bool _disposed;

    ulong Managed.INativeHandle.Handle => UUID;

    internal Texture2D(ulong uuid) : base(uuid)
    {
    }

    /// <summary>Used by the engine to restore a reference from a stored id.</summary>
    /// <param name="handle">The id.</param>
    /// <returns>The texture, or null for 0.</returns>
    public static object? FromHandle(ulong handle) => handle != 0 ? new Texture2D(handle) : null;

    /// <summary>
    /// Loads a texture.
    /// Use Rgba8Unorm for data such as normal or height maps, the default treats pixels as sRGB color.
    /// </summary>
    /// <param name="path">Path relative to the assets directory.</param>
    /// <param name="format">Pixel format.</param>
    /// <returns>The texture, or null if it cannot be loaded.</returns>
    public static Texture2D? Load(string path, TextureFormat format = TextureFormat.Rgba8Srgb)
    {
      ulong uuid;

      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { uuid = InternalCalls.Texture_Load(pathUtf8.View, (uint)format); }

      return uuid != 0 ? new Texture2D(uuid) : null;
    }

    /// <summary>Creates an empty texture that compute shaders can write and materials can sample.</summary>
    /// <param name="width">Width in pixels.</param>
    /// <param name="height">Height in pixels.</param>
    /// <param name="format">Pixel format.</param>
    /// <returns>The texture, or null on failure.</returns>
    public static Texture2D? CreateStorageImage(int width, int height, TextureFormat format)
    {
      ulong uuid;

      unsafe { uuid = InternalCalls.Texture_CreateStorageImage((uint)width, (uint)height, (uint)format); }

      return uuid != 0 ? new Texture2D(uuid) : null;
    }

    /// <summary>
    /// Reads every pixel back from the GPU, blocking.
    /// Width, height and format must match how the texture was created.
    /// Single channel formats fill R only.
    /// </summary>
    /// <param name="width">Width in pixels.</param>
    /// <param name="height">Height in pixels.</param>
    /// <param name="format">Pixel format.</param>
    /// <returns>The pixels row by row.</returns>
    public unsafe Color[] ReadPixels(int width, int height, TextureFormat format)
    {
      var pixels = new Color[width * height];

      fixed (Color* ptr = pixels)
      {
        InternalCalls.Texture_ReadPixels(UUID, (uint)width, (uint)height, (uint)format, ptr);
      }

      return pixels;
    }

    /// <summary>
    /// Whether this texture's pixel data has actually finished uploading to the GPU.
    /// Always true for a CreateStorageImage texture.
    /// For a Load()'d texture, false for a while after Load() returns: the handle is valid immediately, but the real pixel data streams in on a background thread and a per-frame upload budget.
    /// Check this (e.g. once per Update, not in a blocking loop) before a compute shader samples a Load()'d texture, or it reads whatever placeholder/empty data happened to be there at that instant.
    /// </summary>
    public bool IsResident
    {
      get { unsafe { return InternalCalls.Texture_IsResident(UUID); } }
    }

    /// <summary>
    /// Frees this texture's bindless indices and GPU image.
    /// Only call on an instance from CreateStorageImage: never on a shared Load()'d texture.
    /// </summary>
    public void Dispose()
    {
      if (_disposed)
      {
        return;
      }

      unsafe { InternalCalls.Texture_Release(UUID); }

      _disposed = true;
    }

  } // class Texture2D

} // namespace Sbx.Core
