using System;

namespace Sbx.Core.Attributes
{

  /// <summary>Draws a labeled separator above the field in the Inspector, to group the fields that follow.</summary>
  [AttributeUsage(AttributeTargets.Field)]
  public class HeaderAttribute : Attribute
  {
    /// <summary>The title.</summary>
    public string Text { get; set; }

    /// <summary>Creates a header.</summary>
    /// <param name="text">The title.</param>
    public HeaderAttribute(string text)
    {
      Text = text;
    }

  } // class HeaderAttribute

} // namespace Sbx.Core.Attributes
