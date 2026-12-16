using Sbx.Core;

namespace Sbx.Core.UI
{

  /// <summary>Where a canvas is drawn.</summary>
  public enum CanvasRenderMode : uint
  {
    /// <summary>On top of the window.</summary>
    ScreenSpaceOverlay,
    /// <summary>In screen space through a camera.</summary>
    ScreenSpaceCamera,
    /// <summary>At the node's place in the 3D world.</summary>
    WorldSpace,
  }

  /// <summary>
  /// Marks the root of a UI hierarchy: every RectTransform child resolves against this canvas.
  /// Defaults to ScreenSpaceOverlay.
  /// </summary>
  public class Canvas : Component
  {

    /// <summary>
    /// The node whose UIButton, UIToggle or UISlider has keyboard and gamepad focus, or null.
    /// The ui_* actions move it (arrows, D-pad, left stick, Tab) and ui_accept presses it; a click focuses what it hits.
    /// Set it when a menu opens so a gamepad can drive it straight away.
    /// </summary>
    public static Node? FocusedNode
    {
      get { unsafe { var uuid = InternalCalls.Canvas_GetFocused(); return uuid == 0 ? null : Node.Get(uuid); } }
      set { unsafe { InternalCalls.Canvas_SetFocused(value?.UUID ?? 0); } }
    }

    /// <summary>Higher draws on top and wins hit testing ties.</summary>
    public int SortOrder
    {
      get { unsafe { int value; InternalCalls.Canvas_GetSortOrder(UUID, &value); return value; } }
      set { unsafe { InternalCalls.Canvas_SetSortOrder(UUID, value); } }
    }

    /// <summary>Where the canvas is drawn.</summary>
    public CanvasRenderMode Mode
    {
      get { unsafe { uint value = 0; InternalCalls.Canvas_GetMode(UUID, &value); return (CanvasRenderMode)value; } }
      set { unsafe { InternalCalls.Canvas_SetMode(UUID, (uint)value); } }
    }

    /// <summary>WorldSpace only: always face the camera, ignoring the node's own rotation.</summary>
    public bool Billboard
    {
      get { unsafe { return InternalCalls.Canvas_GetBillboard(UUID); } }
      set { unsafe { InternalCalls.Canvas_SetBillboard(UUID, value); } }
    }

    /// <summary>WorldSpace only: world units per canvas pixel.</summary>
    public float WorldScale
    {
      get { unsafe { float value; InternalCalls.Canvas_GetWorldScale(UUID, &value); return value; } }
      set { unsafe { InternalCalls.Canvas_SetWorldScale(UUID, value); } }
    }

    /// <summary>
    /// Whether the cursor is over an interactable UIButton on any canvas.
    /// Check it before world picking so a click on the UI does not fall through.
    /// </summary>
    /// <returns>True if so.</returns>
    public static bool WantsPointerCapture()
    {
      unsafe { return InternalCalls.Canvas_WantsPointerCapture(); }
    }

  } // class Canvas

} // namespace Sbx.Core.UI
