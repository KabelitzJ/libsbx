using System;

namespace Sbx.Core.Attributes
{

  /// <summary>Shows Text when hovering the field in the Inspector.</summary>
  [AttributeUsage(AttributeTargets.Field)]
  public class TooltipAttribute : Attribute
  {
    /// <summary>The help text.</summary>
    public string Text { get; set; }

    /// <summary>Creates a tooltip.</summary>
    /// <param name="text">The help text.</param>
    public TooltipAttribute(string text)
    {
      Text = text;
    }

  } // class TooltipAttribute

} // namespace Sbx.Core.Attributes
