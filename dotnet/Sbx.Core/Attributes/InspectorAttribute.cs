using System;

namespace Sbx.Core.Attributes
{

  /// <summary>How a script field appears in the Inspector: DisplayName overrides the label (empty = the field name), IsReadOnly shows it disabled.</summary>
  [AttributeUsage(AttributeTargets.Field | AttributeTargets.Property)]
  public class InspectorAttribute : Attribute
  {
    /// <summary>Label shown instead of the field name.</summary>
    public string DisplayName { get; set; } = "";
    /// <summary>Shows the field disabled.</summary>
    public bool IsReadOnly { get; set; } = false;

    /// <summary>Creates the attribute without a label.</summary>
    public InspectorAttribute() { }

    /// <summary>Creates the attribute with a label.</summary>
    /// <param name="displayName">The label.</param>
    public InspectorAttribute(string displayName)
    {
      DisplayName = displayName;
    }

  } // class InspectorAttribute

} // namespace Sbx.Core.Attributes
