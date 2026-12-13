using Sbx.Core;
using Sbx.Managed.Interop;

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
        var optionsUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        unsafe { while (!optionsUtf8.Fits(InternalCalls.UIDropdown_GetOptions(UUID, optionsUtf8.Buffer))) { } }
        var joined = optionsUtf8.ToString();
        return joined.Length == 0 ? System.Array.Empty<string>() : joined.Split('\n');
      }
      set
      {
        var valueUtf8 = new Utf8Arg(string.Join("\n", value), stackalloc byte[Utf8Arg.StackSize]);
        unsafe { InternalCalls.UIDropdown_SetOptions(UUID, valueUtf8.View); }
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
