using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>
  /// Dumps in-memory pixel data (e.g.
  /// Texture2D.ReadPixels' output) to a real PNG file on disk, for visually inspecting a compute-baked texture instead of only reading it back into more script code.
  /// Debugging-only: path is a raw filesystem path, not an asset.
  /// </summary>
  public static class DebugImage
  {

    /// <summary>
    /// pixels must be width*height long, row-major.
    /// Each channel is clamped to 0..1 before encoding to a byte.
    /// Creates the destination directory if needed.
    /// Returns false (and logs) on failure.
    /// </summary>
    /// <param name="path">A file system path, not an asset path.</param>
    /// <param name="width">Width in pixels.</param>
    /// <param name="height">Height in pixels.</param>
    /// <param name="pixels">width times height colors, row by row.</param>
    /// <returns>False on failure.</returns>
    public static bool SavePng(string path, int width, int height, Color[] pixels)
    {
      if (pixels.Length != width * height)
      {
        Logger.Error("DebugImage.SavePng: pixels.Length ({0}) does not match width*height ({1})", pixels.Length, width * height);
        return false;
      }

      var bytes = new byte[width * height * 4];

      for (var i = 0; i < pixels.Length; i++)
      {
        var pixel = pixels[i];

        bytes[i * 4 + 0] = ToByte(pixel.R);
        bytes[i * 4 + 1] = ToByte(pixel.G);
        bytes[i * 4 + 2] = ToByte(pixel.B);
        bytes[i * 4 + 3] = ToByte(pixel.A);
      }

      unsafe
      {
        fixed (byte* ptr = bytes)
        {
          var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
          return InternalCalls.Debug_WritePng(pathUtf8.View, (uint)width, (uint)height, ptr);
        }
      }
    }

    private static byte ToByte(float channel)
    {
      return (byte)(System.Math.Clamp(channel, 0.0f, 1.0f) * 255.0f);
    }

  } // class DebugImage

} // namespace Sbx.Core
