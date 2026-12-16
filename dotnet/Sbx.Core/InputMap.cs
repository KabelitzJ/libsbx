using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>The modifiers a key or mouse button binding requires.</summary>
  [System.Flags]
  public enum KeyModifiers
  {
#pragma warning disable CS1591 // The value names are the documentation.
    None = 0,
    Shift = 1,
    Control = 2,
    Alt = 4,
    Super = 8
#pragma warning restore CS1591
  }

  /// <summary>A mouse wheel direction, bindable like a button.</summary>
  public enum MouseWheel
  {
#pragma warning disable CS1591 // The value names are the documentation.
    Up = 0,
    Down = 1,
    Left = 2,
    Right = 3
#pragma warning restore CS1591
  }

  /// <summary>
  /// An action name and its hash. Strings convert implicitly, so every query takes a name.
  /// Store one in a static readonly field to hash the name only once.
  /// </summary>
  public readonly struct InputAction
  {
    /// <summary>The action's name.</summary>
    public string Name { get; }

    internal ulong Hash { get; }

    /// <summary>Creates a reference to the action with this name. It does not have to exist.</summary>
    /// <param name="name">The name.</param>
    /// <exception cref="System.ArgumentNullException">name is null.</exception>
    public InputAction(string name)
    {
      Name = name;
      Hash = HashName(name);
    }

    /// <summary>Converts a name to an action reference.</summary>
    /// <param name="name">The name.</param>
    /// <returns>The reference.</returns>
    /// <exception cref="System.ArgumentNullException">name is null.</exception>
    public static implicit operator InputAction(string name) => new InputAction(name);

    /// <inheritdoc/>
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

  /// <summary>Anything an action can be bound to.</summary>
  public abstract class InputEvent
  {
    /// <summary>Matches every connected gamepad.</summary>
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

    /// <summary>A short label for menus, e.g. "Ctrl+Shift+A" or "Gamepad A". Keys use the current keyboard layout.</summary>
    /// <returns>The label.</returns>
    public string ToDisplayString()
    {
      var native = ToNative();
      var displayStringUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
      unsafe { while (!displayStringUtf8.Fits(InternalCalls.InputEvent_GetDisplayString(&native, displayStringUtf8.Buffer))) { } }
      return displayStringUtf8.ToString();
    }

    /// <inheritdoc/>
    public override string ToString() => ToDisplayString();
  }

  /// <summary>A key by its physical (US layout) position, with the modifiers that must be held.</summary>
  public sealed class InputEventKey : InputEvent
  {
    /// <summary>The key.</summary>
    public KeyCode Key { get; }
    /// <summary>Modifiers that must be held.</summary>
    public KeyModifiers Modifiers { get; }

    /// <summary>Creates a key binding.</summary>
    /// <param name="key">The key.</param>
    /// <param name="modifiers">Modifiers that must be held.</param>
    public InputEventKey(KeyCode key, KeyModifiers modifiers = KeyModifiers.None)
    {
      Key = key;
      Modifiers = modifiers;
    }

    internal override NativeInputEvent ToNative() => new NativeInputEvent(0, (int)Key, (int)Modifiers);
  }

  /// <summary>A mouse button with the modifiers that must be held.</summary>
  public sealed class InputEventMouseButton : InputEvent
  {
    /// <summary>The button.</summary>
    public MouseButton Button { get; }
    /// <summary>Modifiers that must be held.</summary>
    public KeyModifiers Modifiers { get; }

    /// <summary>Creates a mouse button binding.</summary>
    /// <param name="button">The button.</param>
    /// <param name="modifiers">Modifiers that must be held.</param>
    public InputEventMouseButton(MouseButton button, KeyModifiers modifiers = KeyModifiers.None)
    {
      Button = button;
      Modifiers = modifiers;
    }

    internal override NativeInputEvent ToNative() => new NativeInputEvent(1, (int)Button, (int)Modifiers);
  }

  /// <summary>A mouse wheel direction with the modifiers that must be held. Pressed for the frames the wheel turns that way.</summary>
  public sealed class InputEventMouseWheel : InputEvent
  {
    /// <summary>The wheel direction.</summary>
    public MouseWheel Direction { get; }
    /// <summary>Modifiers that must be held.</summary>
    public KeyModifiers Modifiers { get; }

    /// <summary>Creates a wheel binding.</summary>
    /// <param name="direction">The wheel direction.</param>
    /// <param name="modifiers">Modifiers that must be held.</param>
    public InputEventMouseWheel(MouseWheel direction, KeyModifiers modifiers = KeyModifiers.None)
    {
      Direction = direction;
      Modifiers = modifiers;
    }

    internal override NativeInputEvent ToNative() => new NativeInputEvent(2, (int)Direction, (int)Modifiers);
  }

  /// <summary>A gamepad button on one gamepad, or on any with AnyDevice.</summary>
  public sealed class InputEventGamepadButton : InputEvent
  {
    /// <summary>The button.</summary>
    public GamepadButton Button { get; }
    /// <summary>The gamepad slot, or AnyDevice.</summary>
    public int Device { get; }

    /// <summary>Creates a gamepad button binding.</summary>
    /// <param name="button">The button.</param>
    /// <param name="device">The gamepad slot, or AnyDevice.</param>
    public InputEventGamepadButton(GamepadButton button, int device = AnyDevice)
    {
      Button = button;
      Device = device;
    }

    internal override NativeInputEvent ToNative() => new NativeInputEvent(3, (int)Button, device: Device);
  }

  /// <summary>One direction of a gamepad axis on one gamepad, or on any with AnyDevice.</summary>
  public sealed class InputEventGamepadMotion : InputEvent
  {
    /// <summary>The axis.</summary>
    public GamepadAxis Axis { get; }
    /// <summary>Which side of the axis, 1 or -1.</summary>
    public float Direction { get; }
    /// <summary>The gamepad slot, or AnyDevice.</summary>
    public int Device { get; }

    /// <summary>Creates a gamepad axis binding.</summary>
    /// <param name="axis">The axis.</param>
    /// <param name="direction">Negative values mean -1, everything else 1.</param>
    /// <param name="device">The gamepad slot, or AnyDevice.</param>
    public InputEventGamepadMotion(GamepadAxis axis, float direction, int device = AnyDevice)
    {
      Axis = axis;
      Direction = direction < 0.0f ? -1.0f : 1.0f;
      Device = device;
    }

    internal override NativeInputEvent ToNative() => new NativeInputEvent(4, (int)Axis, device: Device, direction: Direction);
  }

  /// <summary>
  /// The running game's input actions. Changes here do not touch the project.
  /// SaveOverrides keeps them for the player in input.yaml, and LoadOverrides applies them again on the next run.
  /// </summary>
  public static class InputMap
  {
    /// <summary>The deadzone of a new action.</summary>
    public const float DefaultDeadzone = 0.2f;

    /// <summary>Adds an action with no events.</summary>
    /// <param name="name">The action's name.</param>
    /// <param name="deadzone">Its deadzone, 0 to 1.</param>
    /// <returns>False if an action with that name exists.</returns>
    public static bool AddAction(string name, float deadzone = DefaultDeadzone)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.InputMap_AddAction(nameUtf8.View, deadzone); }
    }

    /// <summary>Removes an action.</summary>
    /// <param name="action">The action, by name.</param>
    /// <returns>False if there is no such action.</returns>
    public static bool EraseAction(InputAction action)
    {
      unsafe { return InternalCalls.InputMap_EraseAction(action.Hash); }
    }

    /// <summary>Whether the action exists.</summary>
    /// <param name="action">The action, by name.</param>
    /// <returns>True if it does.</returns>
    public static bool HasAction(InputAction action)
    {
      unsafe { return InternalCalls.InputMap_HasAction(action.Hash); }
    }

    /// <summary>Lists the actions.</summary>
    /// <returns>Every action's name, in project order.</returns>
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

    /// <summary>Binds an event to an action.</summary>
    /// <param name="action">The action, by name.</param>
    /// <param name="inputEvent">The event.</param>
    /// <returns>False if the action does not exist or already has the event.</returns>
    public static bool ActionAddEvent(InputAction action, InputEvent inputEvent)
    {
      var native = inputEvent.ToNative();
      unsafe { return InternalCalls.InputMap_ActionAddEvent(action.Hash, &native); }
    }

    /// <summary>Unbinds one event.</summary>
    /// <param name="action">The action, by name.</param>
    /// <param name="inputEvent">The event.</param>
    /// <returns>False if nothing was removed.</returns>
    public static bool ActionEraseEvent(InputAction action, InputEvent inputEvent)
    {
      var native = inputEvent.ToNative();
      unsafe { return InternalCalls.InputMap_ActionEraseEvent(action.Hash, &native); }
    }

    /// <summary>Unbinds all events of an action.</summary>
    /// <param name="action">The action, by name.</param>
    /// <returns>False if there is no such action.</returns>
    public static bool ActionEraseEvents(InputAction action)
    {
      unsafe { return InternalCalls.InputMap_ActionEraseEvents(action.Hash); }
    }

    /// <summary>Lists an action's bindings.</summary>
    /// <param name="action">The action, by name.</param>
    /// <returns>The bound events, empty if there is no such action.</returns>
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

    /// <summary>Sets an action's deadzone.</summary>
    /// <param name="action">The action, by name.</param>
    /// <param name="deadzone">0 to 1.</param>
    /// <returns>False if there is no such action.</returns>
    public static bool ActionSetDeadzone(InputAction action, float deadzone)
    {
      unsafe { return InternalCalls.InputMap_ActionSetDeadzone(action.Hash, deadzone); }
    }

    /// <summary>An action's deadzone.</summary>
    /// <param name="action">The action, by name.</param>
    /// <returns>The deadzone.</returns>
    public static float ActionGetDeadzone(InputAction action)
    {
      unsafe { return InternalCalls.InputMap_ActionGetDeadzone(action.Hash); }
    }

    /// <summary>Drops runtime changes and reloads the project's actions.</summary>
    public static void LoadFromProjectSettings()
    {
      unsafe { InternalCalls.InputMap_LoadFromProjectSettings(); }
    }

    /// <summary>Writes the running actions to the player's input.yaml.</summary>
    /// <returns>True on success.</returns>
    public static bool SaveOverrides()
    {
      unsafe { return InternalCalls.InputMap_SaveOverrides(); }
    }

    /// <summary>Applies the player's input.yaml over the running actions.</summary>
    /// <returns>False if there is none.</returns>
    public static bool LoadOverrides()
    {
      unsafe { return InternalCalls.InputMap_LoadOverrides(); }
    }
  }
}
