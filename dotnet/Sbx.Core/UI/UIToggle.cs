using Sbx.Core;

namespace Sbx.Core.UI
{

  /// <summary>A check box control.</summary>
  public class UIToggle : Component
  {

    /// <summary>Whether it is checked.</summary>
    public bool IsOn
    {
      get { unsafe { return InternalCalls.UIToggle_GetIsOn(UUID); } }
      set { unsafe { InternalCalls.UIToggle_SetIsOn(UUID, value); } }
    }

    /// <summary>Whether the toggle responds to input.</summary>
    public bool Interactable
    {
      get { unsafe { return InternalCalls.UIToggle_GetInteractable(UUID); } }
      set { unsafe { InternalCalls.UIToggle_SetInteractable(UUID, value); } }
    }

  } // class UIToggle

} // namespace Sbx.Core.UI
