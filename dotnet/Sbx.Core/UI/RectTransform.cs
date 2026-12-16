using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.UI
{

  /// <summary>
  /// A UI element's placement within its parent.
  /// With AnchorMin equal to AnchorMax, SizeDelta is the element's size, otherwise it is a margin on the stretched size.
  /// </summary>
  public class RectTransform : Component
  {

    /// <summary>Lower anchor, 0 to 1 of the parent.</summary>
    public Vector2 AnchorMin
    {
      get { unsafe { Vector2 value; InternalCalls.RectTransform_GetAnchorMin(UUID, &value); return value; } }
      set { unsafe { InternalCalls.RectTransform_SetAnchorMin(UUID, &value); } }
    }

    /// <summary>Upper anchor, 0 to 1 of the parent.</summary>
    public Vector2 AnchorMax
    {
      get { unsafe { Vector2 value; InternalCalls.RectTransform_GetAnchorMax(UUID, &value); return value; } }
      set { unsafe { InternalCalls.RectTransform_SetAnchorMax(UUID, &value); } }
    }

    /// <summary>Offset of the pivot from the anchors, in canvas pixels.</summary>
    public Vector2 AnchoredPosition
    {
      get { unsafe { Vector2 value; InternalCalls.RectTransform_GetAnchoredPosition(UUID, &value); return value; } }
      set { unsafe { InternalCalls.RectTransform_SetAnchoredPosition(UUID, &value); } }
    }

    /// <summary>Size, or size difference from the anchored area.</summary>
    public Vector2 SizeDelta
    {
      get { unsafe { Vector2 value; InternalCalls.RectTransform_GetSizeDelta(UUID, &value); return value; } }
      set { unsafe { InternalCalls.RectTransform_SetSizeDelta(UUID, &value); } }
    }

    /// <summary>The element's own reference point, 0 to 1.</summary>
    public Vector2 Pivot
    {
      get { unsafe { Vector2 value; InternalCalls.RectTransform_GetPivot(UUID, &value); return value; } }
      set { unsafe { InternalCalls.RectTransform_SetPivot(UUID, &value); } }
    }

  } // class RectTransform

} // namespace Sbx.Core.UI
