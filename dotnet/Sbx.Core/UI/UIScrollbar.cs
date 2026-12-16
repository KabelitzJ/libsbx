using Sbx.Core;

namespace Sbx.Core.UI
{

  /// <summary>A scrollbar control.</summary>
  public class UIScrollbar : Component
  {

    /// <summary>Handle position, 0 to 1.</summary>
    public float Value
    {
      get { unsafe { float value; InternalCalls.UIScrollbar_GetValue(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIScrollbar_SetValue(UUID, value); } }
    }

    /// <summary>Handle length as a fraction of the track, 0 to 1.</summary>
    public float Size
    {
      get { unsafe { float value; InternalCalls.UIScrollbar_GetSize(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIScrollbar_SetSize(UUID, value); } }
    }

    /// <summary>Whether the scrollbar responds to input.</summary>
    public bool Interactable
    {
      get { unsafe { return InternalCalls.UIScrollbar_GetInteractable(UUID); } }
      set { unsafe { InternalCalls.UIScrollbar_SetInteractable(UUID, value); } }
    }

  } // class UIScrollbar

} // namespace Sbx.Core.UI
