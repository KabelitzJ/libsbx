using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>A mouse button.</summary>
  public enum MouseButton
  {
#pragma warning disable CS1591 // The value names are the documentation.
    Button0 = 0,
    Button1 = 1,
    Button2 = 2,
    Button3 = 3,
    Button4 = 4,
    Button5 = 5,
    Left = Button0,
    Right = Button1,
    Middle = Button2
#pragma warning restore CS1591
  }

  /// <summary>A keyboard key, by its physical (US layout) position. Use Input.GetKeyLabel for the label in the player's layout.</summary>
  public enum KeyCode
  {
#pragma warning disable CS1591 // The value names are the documentation.
    Space = 32,
    Apostrophe = 39, // '
    Comma = 44,      // ,
    Minus = 45,      // -
    Period = 46,     // .
    Slash = 47,      // /

    D0 = 48, // 0
    D1 = 49, // 1
    D2 = 50, // 2
    D3 = 51, // 3
    D4 = 52, // 4
    D5 = 53, // 5
    D6 = 54, // 6
    D7 = 55, // 7
    D8 = 56, // 8
    D9 = 57, // 9

    Semicolon = 59, // ;
    Equal = 61,     // =

    A = 65,
    B = 66,
    C = 67,
    D = 68,
    E = 69,
    F = 70,
    G = 71,
    H = 72,
    I = 73,
    J = 74,
    K = 75,
    L = 76,
    M = 77,
    N = 78,
    O = 79,
    P = 80,
    Q = 81,
    R = 82,
    S = 83,
    T = 84,
    U = 85,
    V = 86,
    W = 87,
    X = 88,
    Y = 89,
    Z = 90,

    LeftBracket = 91,  // [
    Backslash = 92,    // \
    RightBracket = 93, // ]
    GraveAccent = 96,  // `

    World1 = 161, // non-US #1
    World2 = 162, // non-US #2

    // Function keys
    Escape = 256,
    Enter = 257,
    Tab = 258,
    Backspace = 259,
    Insert = 260,
    Delete = 261,
    Right = 262,
    Left = 263,
    Down = 264,
    Up = 265,
    PageUp = 266,
    PageDown = 267,
    Home = 268,
    End = 269,
    CapsLock = 280,
    ScrollLock = 281,
    NumLock = 282,
    PrintScreen = 283,
    Pause = 284,
    F1 = 290,
    F2 = 291,
    F3 = 292,
    F4 = 293,
    F5 = 294,
    F6 = 295,
    F7 = 296,
    F8 = 297,
    F9 = 298,
    F10 = 299,
    F11 = 300,
    F12 = 301,
    F13 = 302,
    F14 = 303,
    F15 = 304,
    F16 = 305,
    F17 = 306,
    F18 = 307,
    F19 = 308,
    F20 = 309,
    F21 = 310,
    F22 = 311,
    F23 = 312,
    F24 = 313,
    F25 = 314,

    // Keypad
    KP0 = 320,
    KP1 = 321,
    KP2 = 322,
    KP3 = 323,
    KP4 = 324,
    KP5 = 325,
    KP6 = 326,
    KP7 = 327,
    KP8 = 328,
    KP9 = 329,
    KPDecimal = 330,
    KPDivide = 331,
    KPMultiply = 332,
    KPSubtract = 333,
    KPAdd = 334,
    KPEnter = 335,
    KPEqual = 336,

    LeftShift = 340,
    LeftControl = 341,
    LeftAlt = 342,
    LeftSuper = 343,
    RightShift = 344,
    RightControl = 345,
    RightAlt = 346,
    RightSuper = 347,
    Menu = 348
#pragma warning restore CS1591
  }

  /// <summary>How the window shows and constrains the cursor.</summary>
  public enum MouseMode : byte
  {
    /// <summary>Shown and free.</summary>
    Visible = 0,
    /// <summary>Invisible over the window, but free.</summary>
    Hidden = 1,
    /// <summary>Hidden and locked, for mouse look. Read <see cref="Input.MouseDelta"/>.</summary>
    Captured = 2,
    /// <summary>Shown and kept inside the window.</summary>
    Confined = 3,
    /// <summary>Hidden and kept inside the window.</summary>
    ConfinedHidden = 4
  }

  /// <summary>A gamepad button in the standard (SDL) layout.</summary>
  public enum GamepadButton
  {
#pragma warning disable CS1591 // The value names are the documentation.
    A = 0,
    B = 1,
    X = 2,
    Y = 3,
    LeftShoulder = 4,
    RightShoulder = 5,
    Back = 6,
    Start = 7,
    Guide = 8,
    LeftStick = 9,
    RightStick = 10,
    DpadUp = 11,
    DpadRight = 12,
    DpadDown = 13,
    DpadLeft = 14
#pragma warning restore CS1591
  }

  /// <summary>A gamepad axis in the standard (SDL) layout.</summary>
  public enum GamepadAxis
  {
#pragma warning disable CS1591 // The value names are the documentation.
    LeftX = 0,
    LeftY = 1,
    RightX = 2,
    RightY = 3,
    TriggerLeft = 4,
    TriggerRight = 5
#pragma warning restore CS1591
  }

  /// <summary>
  /// Keyboard, mouse, gamepad and input action queries.
  /// Prefer actions from the project's input map over raw keys.
  /// Also note: IsXxxPressed means "went down this frame" and IsXxxDown means "is held".
  /// Raw presses and releases last one frame, so OnFixedUpdate can miss them or see them twice: use the action queries there.
  /// </summary>
  public static class Input
  {
    /// <summary>The number of gamepad slots. Device ids run from 0 to GamepadCount - 1.</summary>
    public const int GamepadCount = 16;

    /// <summary>Whether the key went down this frame. False while the keyboard belongs to the editor or UI.</summary>
    /// <param name="keycode">The key, by its physical (US layout) position.</param>
    /// <returns>True if so.</returns>
		public static bool IsKeyPressed(KeyCode keycode)
		{
			unsafe { return InternalCalls.Input_IsKeyPressed(keycode); }
		}

    /// <summary>Whether the key is held. False while the keyboard belongs to the editor or UI.</summary>
    /// <param name="keycode">The key, by its physical (US layout) position.</param>
    /// <returns>True if so.</returns>
		public static bool IsKeyDown(KeyCode keycode)
		{
			unsafe { return InternalCalls.Input_IsKeyDown(keycode); }
		}

    /// <summary>Whether the key went up this frame. False while the keyboard belongs to the editor or UI.</summary>
    /// <param name="keycode">The key, by its physical (US layout) position.</param>
    /// <returns>True if so.</returns>
		public static bool IsKeyReleased(KeyCode keycode)
		{
			unsafe { return InternalCalls.Input_IsKeyReleased(keycode); }
		}

    /// <summary>Whether the mouse button went down this frame. False while the mouse belongs to the editor or UI.</summary>
    /// <param name="button">The mouse button.</param>
    /// <returns>True if so.</returns>
		public static bool IsMouseButtonPressed(MouseButton button)
		{
			unsafe { return InternalCalls.Input_IsMouseButtonPressed(button); }
		}

    /// <summary>Whether the mouse button is held. False while the mouse belongs to the editor or UI.</summary>
    /// <param name="button">The mouse button.</param>
    /// <returns>True if so.</returns>
		public static bool IsMouseButtonDown(MouseButton button)
		{
			unsafe { return InternalCalls.Input_IsMouseButtonDown(button); }
		}

    /// <summary>Whether the mouse button went up this frame. False while the mouse belongs to the editor or UI.</summary>
    /// <param name="button">The mouse button.</param>
    /// <returns>True if so.</returns>
		public static bool IsMouseButtonReleased(MouseButton button)
		{
			unsafe { return InternalCalls.Input_IsMouseButtonReleased(button); }
		}

    /// <summary>The cursor position.</summary>
    /// <returns>The position in window pixels.</returns>
    public static Vector2 MousePosition()
    {
      Vector2 position;
      unsafe { InternalCalls.Input_MousePosition(&position); }
      return position;
    }

    /// <summary>How far the wheel turned this frame.</summary>
    /// <returns>The scroll amount, zero while the mouse belongs to the editor or UI.</returns>
    public static Vector2 ScrollDelta()
    {
      Vector2 scrollDelta;
      unsafe { InternalCalls.Input_ScrollDelta(&scrollDelta); }
      return scrollDelta;
    }

    /// <summary>The cursor's movement this frame. Keeps reporting movement in MouseMode.Captured.</summary>
    /// <returns>The movement in window pixels.</returns>
    public static Vector2 MouseDelta()
    {
      Vector2 mouseDelta;
      unsafe { InternalCalls.Input_MouseDelta(&mouseDelta); }
      return mouseDelta;
    }

    /// <summary>Shows, hides, locks or confines the cursor. In the editor, Escape releases it while the game runs.</summary>
    public static MouseMode MouseMode
    {
      get
      {
        unsafe { return InternalCalls.Input_GetMouseMode(); }
      }
      set
      {
        unsafe { InternalCalls.Input_SetMouseMode(value); }
      }
    }

    /// <summary>The key's label in the current keyboard layout, for on-screen prompts.</summary>
    /// <param name="keycode">The key, by its physical (US layout) position.</param>
    /// <returns>The label.</returns>
    public static string GetKeyLabel(KeyCode keycode)
    {
      var keyLabelUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
      unsafe { while (!keyLabelUtf8.Fits(InternalCalls.Input_GetKeyLabel(keycode, keyLabelUtf8.Buffer))) { } }
      return keyLabelUtf8.ToString();
    }

    /// <summary>Whether a gamepad is connected in the slot.</summary>
    /// <param name="device">The gamepad slot, 0 to GamepadCount - 1.</param>
    /// <returns>True if so.</returns>
    public static bool IsGamepadConnected(int device)
    {
      unsafe { return InternalCalls.Input_IsGamepadConnected(device); }
    }

    /// <summary>Lists the connected gamepads.</summary>
    /// <returns>Their device ids.</returns>
    public static int[] GetConnectedGamepads()
    {
      var devices = new System.Collections.Generic.List<int>();

      for (var device = 0; device < GamepadCount; ++device)
      {
        if (IsGamepadConnected(device))
        {
          devices.Add(device);
        }
      }

      return devices.ToArray();
    }

    /// <summary>The gamepad's name.</summary>
    /// <param name="device">The gamepad slot, 0 to GamepadCount - 1.</param>
    /// <returns>The name, or an empty string if no gamepad is in that slot.</returns>
    public static string GetGamepadName(int device)
    {
      var gamepadNameUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
      unsafe { while (!gamepadNameUtf8.Fits(InternalCalls.Input_GetGamepadName(device, gamepadNameUtf8.Buffer))) { } }
      return gamepadNameUtf8.ToString();
    }

    /// <summary>Whether the gamepad button went down this frame.</summary>
    /// <param name="device">The gamepad slot, 0 to GamepadCount - 1.</param>
    /// <param name="button">The button.</param>
    /// <returns>True if so.</returns>
    public static bool IsGamepadButtonPressed(int device, GamepadButton button)
    {
      unsafe { return InternalCalls.Input_IsGamepadButtonPressed(device, button); }
    }

    /// <summary>Whether the gamepad button is held.</summary>
    /// <param name="device">The gamepad slot, 0 to GamepadCount - 1.</param>
    /// <param name="button">The button.</param>
    /// <returns>True if so.</returns>
    public static bool IsGamepadButtonDown(int device, GamepadButton button)
    {
      unsafe { return InternalCalls.Input_IsGamepadButtonDown(device, button); }
    }

    /// <summary>Whether the gamepad button went up this frame.</summary>
    /// <param name="device">The gamepad slot, 0 to GamepadCount - 1.</param>
    /// <param name="button">The button.</param>
    /// <returns>True if so.</returns>
    public static bool IsGamepadButtonReleased(int device, GamepadButton button)
    {
      unsafe { return InternalCalls.Input_IsGamepadButtonReleased(device, button); }
    }

    /// <summary>The raw axis value, with no deadzone.</summary>
    /// <param name="device">The gamepad slot, 0 to GamepadCount - 1.</param>
    /// <param name="axis">The axis.</param>
    /// <returns>Sticks: -1 to 1, positive right and down. Triggers: 0 to 1.</returns>
    public static float GetGamepadAxis(int device, GamepadAxis axis)
    {
      unsafe { return InternalCalls.Input_GetGamepadAxis(device, axis); }
    }

    /// <summary>Whether the action is held.</summary>
    /// <param name="action">The action, by name.</param>
    /// <param name="exactMatch">Only count a bound key or mouse button with exactly its modifiers held.</param>
    /// <returns>True if so.</returns>
    public static bool IsActionPressed(InputAction action, bool exactMatch = false)
    {
      unsafe { return InternalCalls.Input_IsActionPressed(action.Hash, exactMatch); }
    }

    /// <summary>Whether the action went down this frame. Asked from OnFixedUpdate, true on the first fixed step after the press.</summary>
    /// <param name="action">The action, by name.</param>
    /// <param name="exactMatch">Only count a bound key or mouse button with exactly its modifiers held.</param>
    /// <returns>True if so.</returns>
    public static bool IsActionJustPressed(InputAction action, bool exactMatch = false)
    {
      unsafe { return InternalCalls.Input_IsActionJustPressed(action.Hash, exactMatch); }
    }

    /// <summary>Whether the action went up this frame. Asked from OnFixedUpdate, true on the first fixed step after the release.</summary>
    /// <param name="action">The action, by name.</param>
    /// <param name="exactMatch">Only count a bound key or mouse button with exactly its modifiers held.</param>
    /// <returns>True if so.</returns>
    public static bool IsActionJustReleased(InputAction action, bool exactMatch = false)
    {
      unsafe { return InternalCalls.Input_IsActionJustReleased(action.Hash, exactMatch); }
    }

    /// <summary>The action's strength past its deadzone.</summary>
    /// <param name="action">The action, by name.</param>
    /// <param name="exactMatch">Only count a bound key or mouse button with exactly its modifiers held.</param>
    /// <returns>0 to 1; only 0 or 1 for keys and buttons.</returns>
    public static float GetActionStrength(InputAction action, bool exactMatch = false)
    {
      unsafe { return InternalCalls.Input_GetActionStrength(action.Hash, exactMatch); }
    }

    /// <summary>The action's strength with no deadzone.</summary>
    /// <param name="action">The action, by name.</param>
    /// <param name="exactMatch">Only count a bound key or mouse button with exactly its modifiers held.</param>
    /// <returns>0 to 1.</returns>
    public static float GetActionRawStrength(InputAction action, bool exactMatch = false)
    {
      unsafe { return InternalCalls.Input_GetActionRawStrength(action.Hash, exactMatch); }
    }

    /// <summary>Two opposing actions as one axis.</summary>
    /// <param name="negative">Action for the -1 side.</param>
    /// <param name="positive">Action for the 1 side.</param>
    /// <returns>Strength of positive minus strength of negative.</returns>
    public static float GetAxis(InputAction negative, InputAction positive)
    {
      unsafe { return InternalCalls.Input_GetAxis(negative.Hash, positive.Hash); }
    }

    /// <summary>Four actions as a direction with a circular deadzone, e.g. for movement.</summary>
    /// <param name="negativeX">Action for -X.</param>
    /// <param name="positiveX">Action for +X.</param>
    /// <param name="negativeY">Action for -Y.</param>
    /// <param name="positiveY">Action for +Y.</param>
    /// <param name="deadzone">Circular deadzone; negative averages the four actions' deadzones.</param>
    /// <returns>A vector with length at most 1.</returns>
    public static Vector2 GetVector(InputAction negativeX, InputAction positiveX, InputAction negativeY, InputAction positiveY, float deadzone = -1.0f)
    {
      Vector2 result;
      unsafe { InternalCalls.Input_GetVector(negativeX.Hash, positiveX.Hash, negativeY.Hash, positiveY.Hash, deadzone, &result); }
      return result;
    }

    /// <summary>Gets this frame's first key, mouse button, wheel turn, gamepad button or stick past half its range, for "press a key to rebind" screens.</summary>
    /// <param name="inputEvent">The event, or null.</param>
    /// <returns>True if something was pressed.</returns>
    public static bool TryGetPressedEvent(out InputEvent? inputEvent)
    {
      NativeInputEvent native;

      unsafe
      {
        if (!InternalCalls.Input_TryGetPressedEvent(&native))
        {
          inputEvent = null;
          return false;
        }
      }

      inputEvent = InputEvent.FromNative(native);
      return inputEvent != null;
    }

    /// <summary>Adds or replaces gamepad mappings.</summary>
    /// <param name="mappings">Lines in SDL_GameControllerDB format.</param>
    /// <returns>True if every line parsed.</returns>
    public static bool AddGamepadMappings(string mappings)
    {
      var mappingsUtf8 = new Utf8Arg(mappings, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Input_AddGamepadMappings(mappingsUtf8.View); }
    }
  }
}