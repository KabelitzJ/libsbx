using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /** The modifiers a key or mouse button binding requires. */
  [System.Flags]
  public enum KeyModifiers
  {
    None = 0,
    Shift = 1,
    Control = 2,
    Alt = 4,
    Super = 8
  }

  /** A mouse wheel direction, bindable like a button. */
  public enum MouseWheel
  {
    Up = 0,
    Down = 1,
    Left = 2,
    Right = 3
  }

  /**
   * An action name and its hash. Strings convert implicitly, so every query takes a name;
   * store one in a static readonly field to hash the name only once.
   */
  public readonly struct InputAction
  {
    public string Name { get; }

    internal ulong Hash { get; }

    public InputAction(string name)
    {
      Name = name;
      Hash = HashName(name);
    }

    public static implicit operator InputAction(string name) => new InputAction(name);

    public override string ToString() => Name;

    /** The 64-bit fnv1a hash of the UTF-8 name, byte by byte as signed chars, matching the engine's action_hash. */
    private static ulong HashName(string name)
    {
      var hash = 0xcbf29ce484222325UL;

      foreach (var value in Encoding.UTF8.GetBytes(name))
      {
        hash ^= unchecked((ulong)(long)(sbyte)value);
        hash = unchecked(hash * 0x100000001b3UL);
      }

      return hash;
    }
  }

  /** Mirrors the engine's input_event_data. */
  [StructLayout(LayoutKind.Sequential)]
  internal struct NativeInputEvent
  {
    public uint Kind;
    public int Code;
    public int Modifiers;
    public int Device;
    public float Direction;

    public NativeInputEvent(uint kind, int code, int modifiers = 0, int device = -1, float direction = 1.0f)
    {
      Kind = kind;
      Code = code;
      Modifiers = modifiers;
      Device = device;
      Direction = direction;
    }
  }

  /** Anything an action can be bound to. */
  public abstract class InputEvent
  {
    /** Matches every connected gamepad. */
    public const int AnyDevice = -1;

    internal abstract NativeInputEvent ToNative();

    internal static InputEvent? FromNative(in NativeInputEvent native)
    {
      return native.Kind switch
      {
        0 => new InputEventKey((KeyCode)native.Code, (KeyModifiers)native.Modifiers),
        1 => new InputEventMouseButton((MouseButton)native.Code, (KeyModifiers)native.Modifiers),
        2 => new InputEventMouseWheel((MouseWheel)native.Code, (KeyModifiers)native.Modifiers),
        3 => new InputEventGamepadButton((GamepadButton)native.Code, native.Device),
        4 => new InputEventGamepadMotion((GamepadAxis)native.Code, native.Direction, native.Device),
        _ => null
      };
    }

    /** A short label for menus, e.g. "Ctrl+Shift+A", "Mouse Wheel Up", "Gamepad A", "Gamepad Left Stick X-". Keys use the current keyboard layout. */
    public string ToDisplayString()
    {
      var native = ToNative();
      var displayStringUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
      unsafe { while (!displayStringUtf8.Fits(InternalCalls.InputEvent_GetDisplayString(&native, displayStringUtf8.Buffer))) { } }
      return displayStringUtf8.ToString();
    }

    public override string ToString() => ToDisplayString();
  }

  /** A key by its physical (US layout) position, with the modifiers that must be held. */
  public sealed class InputEventKey : InputEvent
  {
    public KeyCode Key { get; }
    public KeyModifiers Modifiers { get; }

    public InputEventKey(KeyCode key, KeyModifiers modifiers = KeyModifiers.None)
    {
      Key = key;
      Modifiers = modifiers;
    }

    internal override NativeInputEvent ToNative() => new NativeInputEvent(0, (int)Key, (int)Modifiers);
  }

  /** A mouse button with the modifiers that must be held. */
  public sealed class InputEventMouseButton : InputEvent
  {
    public MouseButton Button { get; }
    public KeyModifiers Modifiers { get; }

    public InputEventMouseButton(MouseButton button, KeyModifiers modifiers = KeyModifiers.None)
    {
      Button = button;
      Modifiers = modifiers;
    }

    internal override NativeInputEvent ToNative() => new NativeInputEvent(1, (int)Button, (int)Modifiers);
  }

  /** A mouse wheel direction with the modifiers that must be held; pressed for the frames the wheel turns that way. */
  public sealed class InputEventMouseWheel : InputEvent
  {
    public MouseWheel Direction { get; }
    public KeyModifiers Modifiers { get; }

    public InputEventMouseWheel(MouseWheel direction, KeyModifiers modifiers = KeyModifiers.None)
    {
      Direction = direction;
      Modifiers = modifiers;
    }

    internal override NativeInputEvent ToNative() => new NativeInputEvent(2, (int)Direction, (int)Modifiers);
  }

  /** A gamepad button on one gamepad, or on any with AnyDevice. */
  public sealed class InputEventGamepadButton : InputEvent
  {
    public GamepadButton Button { get; }
    public int Device { get; }

    public InputEventGamepadButton(GamepadButton button, int device = AnyDevice)
    {
      Button = button;
      Device = device;
    }

    internal override NativeInputEvent ToNative() => new NativeInputEvent(3, (int)Button, device: Device);
  }

  /** One direction (1 or -1) of a gamepad axis on one gamepad, or on any with AnyDevice. */
  public sealed class InputEventGamepadMotion : InputEvent
  {
    public GamepadAxis Axis { get; }
    public float Direction { get; }
    public int Device { get; }

    public InputEventGamepadMotion(GamepadAxis axis, float direction, int device = AnyDevice)
    {
      Axis = axis;
      Direction = direction < 0.0f ? -1.0f : 1.0f;
      Device = device;
    }

    internal override NativeInputEvent ToNative() => new NativeInputEvent(4, (int)Axis, device: Device, direction: Direction);
  }

  /**
   * The running game's actions. Changes here don't touch the project; SaveOverrides keeps them
   * for the player in input.yaml, and LoadOverrides applies them again on the next run.
   */
  public static class InputMap
  {
    public const float DefaultDeadzone = 0.2f;

    /** Adds an action with no events; false if one with that name exists. */
    public static bool AddAction(string name, float deadzone = DefaultDeadzone)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.InputMap_AddAction(nameUtf8.View, deadzone); }
    }

    public static bool EraseAction(InputAction action)
    {
      unsafe { return InternalCalls.InputMap_EraseAction(action.Hash); }
    }

    public static bool HasAction(InputAction action)
    {
      unsafe { return InternalCalls.InputMap_HasAction(action.Hash); }
    }

    /** Every action's name, in project order. */
    public static string[] GetActions()
    {
      unsafe
      {
        var count = InternalCalls.InputMap_GetActionCount();
        var names = new string[count];
        Span<byte> stack = stackalloc byte[Utf8Result.StackSize];

        for (var index = 0; index < count; ++index)
        {
          var actionNameUtf8 = new Utf8Result(stack);
          while (!actionNameUtf8.Fits(InternalCalls.InputMap_GetActionName(index, actionNameUtf8.Buffer))) { }
          names[index] = actionNameUtf8.ToString();
        }

        return names;
      }
    }

    /** Binds an event; false if the action doesn't exist or already has it. */
    public static bool ActionAddEvent(InputAction action, InputEvent inputEvent)
    {
      var native = inputEvent.ToNative();
      unsafe { return InternalCalls.InputMap_ActionAddEvent(action.Hash, &native); }
    }

    public static bool ActionEraseEvent(InputAction action, InputEvent inputEvent)
    {
      var native = inputEvent.ToNative();
      unsafe { return InternalCalls.InputMap_ActionEraseEvent(action.Hash, &native); }
    }

    public static bool ActionEraseEvents(InputAction action)
    {
      unsafe { return InternalCalls.InputMap_ActionEraseEvents(action.Hash); }
    }

    public static InputEvent[] ActionGetEvents(InputAction action)
    {
      unsafe
      {
        var count = InternalCalls.InputMap_ActionGetEventCount(action.Hash);
        var events = new List<InputEvent>(count);

        for (var index = 0; index < count; ++index)
        {
          NativeInputEvent native;

          if (InternalCalls.InputMap_ActionGetEvent(action.Hash, index, &native) && InputEvent.FromNative(native) is InputEvent inputEvent)
          {
            events.Add(inputEvent);
          }
        }

        return events.ToArray();
      }
    }

    public static bool ActionSetDeadzone(InputAction action, float deadzone)
    {
      unsafe { return InternalCalls.InputMap_ActionSetDeadzone(action.Hash, deadzone); }
    }

    public static float ActionGetDeadzone(InputAction action)
    {
      unsafe { return InternalCalls.InputMap_ActionGetDeadzone(action.Hash); }
    }

    /** Drops runtime changes and reloads the project's actions. */
    public static void LoadFromProjectSettings()
    {
      unsafe { InternalCalls.InputMap_LoadFromProjectSettings(); }
    }

    /** Writes the running actions to the player's input.yaml. */
    public static bool SaveOverrides()
    {
      unsafe { return InternalCalls.InputMap_SaveOverrides(); }
    }

    /** Applies the player's input.yaml over the running actions; false if there is none. */
    public static bool LoadOverrides()
    {
      unsafe { return InternalCalls.InputMap_LoadOverrides(); }
    }
  }
}
