using Sbx.Core;
using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core.UI
{

  /** Where a UIText's lines sit in its rect, per axis: Start is left/top. */
  public enum TextAlign : uint
  {
    Start,
    Center,
    End,
  }

  /** What a UIText does with text that doesn't fit its rect. */
  public enum TextOverflow : uint
  {
    Overflow,
    Ellipsis,
  }

  public class UIText : Component
  {

    public TextAlign HorizontalAlign
    {
      get { unsafe { uint horizontal = 0, vertical = 0; InternalCalls.UIText_GetAlignment(UUID, &horizontal, &vertical); return (TextAlign)horizontal; } }
      set => SetAlignment(value, VerticalAlign);
    }

    public TextAlign VerticalAlign
    {
      get { unsafe { uint horizontal = 0, vertical = 0; InternalCalls.UIText_GetAlignment(UUID, &horizontal, &vertical); return (TextAlign)vertical; } }
      set => SetAlignment(HorizontalAlign, value);
    }

    public void SetAlignment(TextAlign horizontal, TextAlign vertical)
    {
      unsafe { InternalCalls.UIText_SetAlignment(UUID, (uint)horizontal, (uint)vertical); }
    }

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

    public float FontSize
    {
      get { unsafe { float value; InternalCalls.UIText_GetFontSize(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIText_SetFontSize(UUID, value); } }
    }

    public Color Color
    {
      get { unsafe { Color value; InternalCalls.UIText_GetColor(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIText_SetColor(UUID, &value); } }
    }

    /** Reads [b], [i], [color=red|#rrggbb], [size=24], [img]icons/coin.png[/img] (also [img=32] or [img=32x16]) and [lb]/[rb] for literal brackets. */
    public bool RichText
    {
      get => Formatting.RichText != 0;
      set { var formatting = Formatting; formatting.RichText = value ? 1u : 0u; Formatting = formatting; }
    }

    /** Breaks lines at spaces, or between ideographs, to fit the rect's width. */
    public bool Wrap
    {
      get => Formatting.Wrap != 0;
      set { var formatting = Formatting; formatting.Wrap = value ? 1u : 0u; Formatting = formatting; }
    }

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

    /** Assigns (or reassigns) which font asset this text renders with. path is project-relative, e.g. "fonts/Roboto-Regular.ttf". */
    public void LoadFont(string path)
    {
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.UIText_LoadFont(UUID, pathUtf8.View); }
    }

  } // class UIText

} // namespace Sbx.Core.UI
