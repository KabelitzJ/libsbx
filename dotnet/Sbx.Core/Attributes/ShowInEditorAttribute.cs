using System;

namespace Sbx.Core.Attributes
{

  /// <summary>Deprecated, use Inspector.</summary>
  [Obsolete("Use [Inspector] instead.")]
  [AttributeUsage(AttributeTargets.Field | AttributeTargets.Property)]
  public class ShowInEditorAttribute : Attribute
  {
    /// <summary>Label shown instead of the field name.</summary>
    public string DisplayName { get; set; } = "";
    /// <summary>Shows the field disabled.</summary>
    public bool IsReadOnly { get; set; } = false;

    /// <summary>Creates the attribute without a label.</summary>
    public ShowInEditorAttribute() { }

    /// <summary>Creates the attribute with a label.</summary>
    /// <param name="displayName">The label.</param>
    public ShowInEditorAttribute(string displayName)
    {
      DisplayName = displayName;
    }

  } // class ShowInEditorAttribute
  
} // namespace Sbx.Attributes
