using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.UI
{

  /// <summary>A clickable UI element.</summary>
  public class UIButton : Component
  {

    /// <summary>Whether the button responds to input.</summary>
    public bool Interactable
    {
      get { unsafe { return InternalCalls.UIButton_GetInteractable(UUID); } }
      set { unsafe { InternalCalls.UIButton_SetInteractable(UUID, value); } }
    }

    /// <summary>Tint when idle.</summary>
    public Color NormalColor
    {
      get { unsafe { Color value; InternalCalls.UIButton_GetNormalColor(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIButton_SetNormalColor(UUID, &value); } }
    }

    /// <summary>Tint under the pointer.</summary>
    public Color HoveredColor
    {
      get { unsafe { Color value; InternalCalls.UIButton_GetHoveredColor(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIButton_SetHoveredColor(UUID, &value); } }
    }

    /// <summary>Tint while held.</summary>
    public Color PressedColor
    {
      get { unsafe { Color value; InternalCalls.UIButton_GetPressedColor(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIButton_SetPressedColor(UUID, &value); } }
    }

    /// <summary>Whether the pointer is over the button.</summary>
    public bool IsHovered
    {
      get { unsafe { return InternalCalls.UIButton_GetIsHovered(UUID); } }
    }

    /// <summary>Whether the button is held down.</summary>
    public bool IsPressed
    {
      get { unsafe { return InternalCalls.UIButton_GetIsPressed(UUID); } }
    }

    /// <summary>Whether the button was clicked this frame.</summary>
    public bool WasClicked
    {
      get { unsafe { return InternalCalls.UIButton_GetWasClicked(UUID); } }
    }

  } // class UIButton

} // namespace Sbx.Core.UI
