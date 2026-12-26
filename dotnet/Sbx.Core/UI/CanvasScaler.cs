using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.UI
{

  /// <summary>How a canvas adapts to the size of the screen.</summary>
  public enum CanvasScaleMode : uint
  {
    /// <summary>One canvas pixel is always one screen pixel.</summary>
    ConstantPixelSize,
    /// <summary>The canvas grows and shrinks with the screen, compared to the reference resolution.</summary>
    ScaleWithScreenSize,
    /// <summary>Not implemented yet, behaves like ConstantPixelSize.</summary>
    ConstantPhysicalSize
  } // enum CanvasScaleMode

  /// <summary>Fits a canvas to the size of the screen. It goes on the same node as the Canvas.</summary>
  public class CanvasScaler : Component
  {

    /// <summary>How the canvas adapts.</summary>
    public CanvasScaleMode Mode
    {
      get { unsafe { return (CanvasScaleMode)InternalCalls.CanvasScaler_GetMode(UUID); } }
      set { unsafe { InternalCalls.CanvasScaler_SetMode(UUID, (uint)value); } }
    }

    /// <summary>ScaleWithScreenSize only: the screen size in pixels at which the canvas is drawn unscaled.</summary>
    public Vector2 ReferenceResolution
    {
      get { unsafe { Vector2 value; InternalCalls.CanvasScaler_GetReferenceResolution(UUID, &value); return value; } }
      set { unsafe { InternalCalls.CanvasScaler_SetReferenceResolution(UUID, &value); } }
    }

    /// <summary>ScaleWithScreenSize only: whether the scale follows the screen's width, at 0, its height, at 1, or a mix of both.</summary>
    public float MatchWidthOrHeight
    {
      get { unsafe { float value; InternalCalls.CanvasScaler_GetMatchWidthOrHeight(UUID, &value); return value; } }
      set { unsafe { InternalCalls.CanvasScaler_SetMatchWidthOrHeight(UUID, value); } }
    }

    /// <summary>Screen pixels per canvas pixel right now, for a canvas on top of the window. Divide a screen position by it to get the position on the canvas.</summary>
    public float ScaleFactor
    {
      get { unsafe { float value = 1.0f; InternalCalls.CanvasScaler_GetScaleFactor(UUID, &value); return value; } }
    }

  } // class CanvasScaler

} // namespace Sbx.Core.UI
