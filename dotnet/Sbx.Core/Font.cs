using System.Runtime.InteropServices;
using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core
{
  /// <summary>
  /// One glyph, per 1 unit of font size, y down: its quad starts BearingX right of the pen and BearingY below the baseline (negative: above), Width x Height big, and the pen then moves Advance.
  /// Uv is the quad's rect in the font's atlas (x0, y0, x1, y1).
  ///
  /// </summary>
  [StructLayout(LayoutKind.Sequential)]
  public struct FontGlyph
  {
    /// <summary>Left of the glyph in the atlas.</summary>
    public float UvX0;
    /// <summary>Top of the glyph in the atlas.</summary>
    public float UvY0;
    /// <summary>Right of the glyph in the atlas.</summary>
    public float UvX1;
    /// <summary>Bottom of the glyph in the atlas.</summary>
    public float UvY1;
    /// <summary>Glyph width per unit of font size.</summary>
    public float Width;
    /// <summary>Glyph height per unit of font size.</summary>
    public float Height;
    /// <summary>Offset from the pen to the quad's left edge.</summary>
    public float BearingX;
    /// <summary>Offset from the baseline to the quad's top, negative is above.</summary>
    public float BearingY;
    /// <summary>How far the pen moves.</summary>
    public float Advance;
  } // struct FontGlyph

  /// <summary>
  /// A TTF font as the engine cooks it: a single-channel SDF atlas (0.5 = glyph edge) plus glyph metrics, codepoints 32..255: for scripts that lay text out themselves (e.g. text along a curve in the world) instead of through UIText.
  /// Bind the atlas with Material.SetTexture(string, Font) (or SetGenericTexture(int, Font) for a shader without properties).
  /// A shared, cached asset like Texture2D.Load's; nothing to dispose.
  /// </summary>
  public sealed class Font : Managed.INativeHandle
  {
    private readonly ulong _uuid;

    /// <summary>The asset's id.</summary>
    public ulong UUID => _uuid;

    ulong Managed.INativeHandle.Handle => _uuid;

    internal Font(ulong uuid)
    {
      _uuid = uuid;
    }

    /// <summary>Used by the engine to restore a reference from a stored id.</summary>
    /// <param name="handle">The id.</param>
    /// <returns>The font, or null for 0.</returns>
    public static object? FromHandle(ulong handle) => handle != 0 ? new Font(handle) : null;

    /// <summary>Loads a font.</summary>
    /// <param name="path">Path relative to the assets directory.</param>
    /// <returns>The font, or null if it cannot be loaded.</returns>
    public static Font? Load(string path)
    {
      ulong uuid;
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { uuid = InternalCalls.Font_Load(pathUtf8.View); }
      return uuid != 0 ? new Font(uuid) : null;
    }

    /// <summary>
    /// False for a while after Load: glyphs and atlas stream in on a background thread.
    /// TryGetGlyph fails until then.
    /// </summary>
    public bool IsResident
    {
      get { unsafe { return InternalCalls.Font_IsResident(_uuid); } }
    }

    /// <summary>Gets one glyph.</summary>
    /// <param name="character">The character, codepoints 32 to 255.</param>
    /// <param name="glyph">The glyph.</param>
    /// <returns>False while loading or for a missing glyph.</returns>
    public bool TryGetGlyph(char character, out FontGlyph glyph)
    {
      FontGlyph result;
      bool found;
      unsafe { found = InternalCalls.Font_GetGlyph(_uuid, character, &result); }
      glyph = found ? result : default;
      return found;
    }

    /// <summary>Line height per unit of font size.</summary>
    public float LineHeight => Metrics().X;
    /// <summary>Ascent per unit of font size.</summary>
    public float Ascent => Metrics().Y;
    /// <summary>Descent per unit of font size.</summary>
    public float Descent => Metrics().Z;

    private Vector3 Metrics()
    {
      Vector3 metrics;
      unsafe { InternalCalls.Font_GetMetrics(_uuid, &metrics); }
      return metrics;
    }

  } // class Font

} // namespace Sbx.Core
