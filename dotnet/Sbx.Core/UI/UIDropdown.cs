using Sbx.Core;

namespace Sbx.Core.UI
{

  /** A button that opens a list of text options; picking one sets Value and calls OnValueChanged on the node's scripts. */
  public class UIDropdown : Component
  {

    /** The options as a copy: assign a new array to change them. Options can't contain line breaks. */
    public string[] Options
    {
      get
      {
        string? joined;
        unsafe { joined = InternalCalls.Strings.UIDropdown_GetOptions(UUID); }
        return string.IsNullOrEmpty(joined) ? System.Array.Empty<string>() : joined.Split('\n');
      }
      set
      {
        unsafe { InternalCalls.Strings.UIDropdown_SetOptions(UUID, string.Join("\n", value)); }
      }
    }

    /** The index of the selected option. Setting it doesn't call OnValueChanged. */
    public int Value
    {
      get { unsafe { return InternalCalls.UIDropdown_GetValue(UUID); } }
      set { unsafe { InternalCalls.UIDropdown_SetValue(UUID, value); } }
    }

    /** The selected option's text, or null if Value is out of range. */
    public string? SelectedText
    {
      get
      {
        var options = Options;
        var value = Value;
        return value >= 0 && value < options.Length ? options[value] : null;
      }
    }

  } // class UIDropdown

} // namespace Sbx.Core.UI
