using Sbx.Core;
using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core.UI
{

  /// <summary>Which characters an input field accepts.</summary>
  public enum InputContentType : uint
  {
    /// <summary>Any text.</summary>
    Standard,
    /// <summary>Whole numbers.</summary>
    Integer,
    /// <summary>Numbers with a decimal point.</summary>
    Decimal,
    /// <summary>Letters and digits.</summary>
    Alphanumeric,
    /// <summary>Email address characters.</summary>
    Email,
    /// <summary>Any text, shown masked.</summary>
    Password,
  }

  /// <summary>A text box: edited with the keyboard while focused; OnValueChanged, OnSubmit and OnEndEdit reach the node's scripts.</summary>
  public class UIInputField : Component
  {

    /// <summary>The field's content.</summary>
    public string? Text
    {
      get
      {
        var textUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        unsafe { while (!textUtf8.Fits(InternalCalls.UIInputField_GetText(UUID, textUtf8.Buffer))) { } }
        return textUtf8.ToString();
      }
      set
      {
        var valueUtf8 = new Utf8Arg(value, stackalloc byte[Utf8Arg.StackSize]);
        unsafe { InternalCalls.UIInputField_SetText(UUID, valueUtf8.View); }
      }
    }

    /// <summary>Shown in the placeholder color while Text is empty.</summary>
    public string? Placeholder
    {
      get
      {
        var placeholderUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        unsafe { while (!placeholderUtf8.Fits(InternalCalls.UIInputField_GetPlaceholder(UUID, placeholderUtf8.Buffer))) { } }
        return placeholderUtf8.ToString();
      }
      set
      {
        var valueUtf8 = new Utf8Arg(value, stackalloc byte[Utf8Arg.StackSize]);
        unsafe { InternalCalls.UIInputField_SetPlaceholder(UUID, valueUtf8.View); }
      }
    }

    /// <summary>Which characters are accepted.</summary>
    public InputContentType ContentType
    {
      get => (InputContentType)Options.ContentType;
      set { var options = Options; options.ContentType = (uint)value; Options = options; }
    }

    /// <summary>The most characters Text can hold; 0 for no limit.</summary>
    public uint CharacterLimit
    {
      get => Options.CharacterLimit;
      set { var options = Options; options.CharacterLimit = value; Options = options; }
    }

    /// <summary>Whether the field accepts line breaks.</summary>
    public bool MultiLine
    {
      get => (Options.Flags & 1u) != 0;
      set => SetFlag(1u, value);
    }

    /// <summary>Whether the user can edit the text.</summary>
    public bool ReadOnly
    {
      get => (Options.Flags & 2u) != 0;
      set => SetFlag(2u, value);
    }

    /// <summary>Whether the field responds to input.</summary>
    public bool Interactable
    {
      get => (Options.Flags & 4u) != 0;
      set => SetFlag(4u, value);
    }

    /// <summary>Whether the keyboard is editing this field; setting true focuses it with all text selected.</summary>
    public bool IsEditing
    {
      get { unsafe { return InternalCalls.UIInputField_IsEditing(UUID); } }
      set { unsafe { InternalCalls.UIInputField_SetEditing(UUID, value); } }
    }

    /// <summary>In canvas pixels.</summary>
    public float FontSize
    {
      get { unsafe { float value; InternalCalls.UIInputField_GetFontSize(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIInputField_SetFontSize(UUID, value); } }
    }

    /// <summary>The color of the content and of the caret.</summary>
    public Color TextColor
    {
      get { unsafe { Color value; InternalCalls.UIInputField_GetTextColor(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIInputField_SetTextColor(UUID, &value); } }
    }

    /// <summary>The color behind the text. Make it transparent to put the field on a picture.</summary>
    public Color BackgroundColor
    {
      get { unsafe { Color value; InternalCalls.UIInputField_GetBackgroundColor(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIInputField_SetBackgroundColor(UUID, &value); } }
    }

    /// <summary>Changes the font. Without one, the engine's own is used.</summary>
    /// <param name="path">Path relative to the assets directory, e.g. "fonts/Roboto-Regular.ttf".</param>
    public void LoadFont(string path)
    {
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.UIInputField_LoadFont(UUID, pathUtf8.View); }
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
