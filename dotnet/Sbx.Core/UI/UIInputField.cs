using Sbx.Core;

namespace Sbx.Core.UI
{

  /** Declaration order matches canvas::input_content_type. */
  public enum InputContentType : uint
  {
    Standard,
    Integer,
    Decimal,
    Alphanumeric,
    Email,
    Password,
  }

  /** A text box: edited with the keyboard while focused; OnValueChanged, OnSubmit and OnEndEdit reach the node's scripts. */
  public class UIInputField : Component
  {

    public string? Text
    {
      get { unsafe { return InternalCalls.Strings.UIInputField_GetText(UUID); } }
      set { unsafe { InternalCalls.Strings.UIInputField_SetText(UUID, value); } }
    }

    /** Shown in the placeholder color while Text is empty. */
    public string? Placeholder
    {
      get { unsafe { return InternalCalls.Strings.UIInputField_GetPlaceholder(UUID); } }
      set { unsafe { InternalCalls.Strings.UIInputField_SetPlaceholder(UUID, value); } }
    }

    public InputContentType ContentType
    {
      get => (InputContentType)Options.ContentType;
      set { var options = Options; options.ContentType = (uint)value; Options = options; }
    }

    /** The most characters Text can hold; 0 for no limit. */
    public uint CharacterLimit
    {
      get => Options.CharacterLimit;
      set { var options = Options; options.CharacterLimit = value; Options = options; }
    }

    public bool MultiLine
    {
      get => (Options.Flags & 1u) != 0;
      set => SetFlag(1u, value);
    }

    public bool ReadOnly
    {
      get => (Options.Flags & 2u) != 0;
      set => SetFlag(2u, value);
    }

    public bool Interactable
    {
      get => (Options.Flags & 4u) != 0;
      set => SetFlag(4u, value);
    }

    /** Whether the keyboard is editing this field; setting true focuses it with all text selected. */
    public bool IsEditing
    {
      get { unsafe { return InternalCalls.UIInputField_IsEditing(UUID); } }
      set { unsafe { InternalCalls.UIInputField_SetEditing(UUID, value); } }
    }

    private void SetFlag(uint flag, bool value)
    {
      var options = Options;
      options.Flags = value ? options.Flags | flag : options.Flags & ~flag;
      Options = options;
    }

    private (uint ContentType, uint CharacterLimit, uint Flags) Options
    {
      get { unsafe { uint contentType = 0, characterLimit = 0, flags = 0; InternalCalls.UIInputField_GetOptions(UUID, &contentType, &characterLimit, &flags); return (contentType, characterLimit, flags); } }
      set { unsafe { InternalCalls.UIInputField_SetOptions(UUID, value.ContentType, value.CharacterLimit, value.Flags); } }
    }

  } // class UIInputField

} // namespace Sbx.Core.UI
