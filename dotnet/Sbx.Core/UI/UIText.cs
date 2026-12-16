using Sbx.Core;
using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core.UI
{

  /// <summary>Where a UIText's lines sit in its rect, per axis: Start is left/top.</summary>
  public enum TextAlign : uint
  {
    /// <summary>Left or top.</summary>
    Start,
    /// <summary>Centered.</summary>
    Center,
    /// <summary>Right or bottom.</summary>
    End,
  }

  /// <summary>What a UIText does with text that doesn't fit its rect.</summary>
  public enum TextOverflow : uint
  {
    /// <summary>What happens to text that does not fit.</summary>
    Overflow,
    /// <summary>Text is cut off with an ellipsis.</summary>
    Ellipsis,
  }

  /// <summary>Draws text in a UI element.</summary>
  public class UIText : Component
  {

    /// <summary>Horizontal alignment.</summary>
    public TextAlign HorizontalAlign
    {
      get { unsafe { uint horizontal = 0, vertical = 0; InternalCalls.UIText_GetAlignment(UUID, &horizontal, &vertical); return (TextAlign)horizontal; } }
      set => SetAlignment(value, VerticalAlign);
    }

    /// <summary>Vertical alignment.</summary>
    public TextAlign VerticalAlign
    {
      get { unsafe { uint horizontal = 0, vertical = 0; InternalCalls.UIText_GetAlignment(UUID, &horizontal, &vertical); return (TextAlign)vertical; } }
      set => SetAlignment(HorizontalAlign, value);
    }

    /// <summary>Sets both alignments.</summary>
    /// <param name="horizontal">Horizontal alignment.</param>
    /// <param name="vertical">Vertical alignment.</param>
    public void SetAlignment(TextAlign horizontal, TextAlign vertical)
    {
      unsafe { InternalCalls.UIText_SetAlignment(UUID, (uint)horizontal, (uint)vertical); }
    }

    /// <summary>The text.</summary>
    public string? Text
    {
      get
      {
        var textUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        unsafe { while (!textUtf8.Fits(InternalCalls.UIText_GetText(UUID, textUtf8.Buffer))) { } }
        return textUtf8.ToString();
      }
      set
      {
        var valueUtf8 = new Utf8Arg(value, stackalloc byte[Utf8Arg.StackSize]);
        unsafe { InternalCalls.UIText_SetText(UUID, valueUtf8.View); }
      }
    }

    /// <summary>In canvas pixels.</summary>
    public float FontSize
    {
      get { unsafe { float value; InternalCalls.UIText_GetFontSize(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIText_SetFontSize(UUID, value); } }
    }

    /// <summary>The text color.</summary>
    public Color Color
    {
      get { unsafe { Color value; InternalCalls.UIText_GetColor(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIText_SetColor(UUID, &value); } }
    }

    /// <summary>Reads [b], [i], [color=red|#rrggbb], [size=24], [img]icons/coin.png[/img] (also [img=32] or [img=32x16]) and [lb]/[rb] for literal brackets.</summary>
    public bool RichText
    {
      get => Formatting.RichText != 0;
      set { var formatting = Formatting; formatting.RichText = value ? 1u : 0u; Formatting = formatting; }
    }

    /// <summary>Breaks lines at spaces, or between ideographs, to fit the rect's width.</summary>
    public bool Wrap
    {
      get => Formatting.Wrap != 0;
      set { var formatting = Formatting; formatting.Wrap = value ? 1u : 0u; Formatting = formatting; }
    }

    /// <summary>What happens to text that does not fit.</summary>
    public TextOverflow Overflow
    {
      get => (TextOverflow)Formatting.Overflow;
      set { var formatting = Formatting; formatting.Overflow = (uint)value; Formatting = formatting; }
    }

    private (uint RichText, uint Wrap, uint Overflow) Formatting
    {
      get { unsafe { uint richText = 0, wrap = 0, overflow = 0; InternalCalls.UIText_GetFormatting(UUID, &richText, &wrap, &overflow); return (richText, wrap, overflow); } }
      set { unsafe { InternalCalls.UIText_SetFormatting(UUID, value.RichText, value.Wrap, value.Overflow); } }
    }

    /// <summary>Assigns (or reassigns) which font asset this text renders with. path is project-relative, e.g. "fonts/Roboto-Regular.ttf".</summary>
    /// <param name="path">Path relative to the assets directory.</param>
    public void LoadFont(string path)
    {
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.UIText_LoadFont(UUID, pathUtf8.View); }
    }

  } // class UIText

} // namespace Sbx.Core.UI
