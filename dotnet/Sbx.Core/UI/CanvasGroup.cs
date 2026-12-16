using Sbx.Core;

namespace Sbx.Core.UI
{

  /// <summary>Fades and disables a whole UI subtree at once.</summary>
  public class CanvasGroup : Component
  {

    /// <summary>Opacity multiplier, 0 to 1.</summary>
    public float Alpha
    {
      get { unsafe { float value; InternalCalls.CanvasGroup_GetAlpha(UUID, &value); return value; } }
      set { unsafe { InternalCalls.CanvasGroup_SetAlpha(UUID, value); } }
    }

    /// <summary>Whether controls below respond to input.</summary>
    public bool Interactable
    {
      get { unsafe { return InternalCalls.CanvasGroup_GetInteractable(UUID); } }
      set { unsafe { InternalCalls.CanvasGroup_SetInteractable(UUID, value); } }
    }

    /// <summary>Whether elements below catch the pointer.</summary>
    public bool BlocksRaycasts
    {
      get { unsafe { return InternalCalls.CanvasGroup_GetBlocksRaycasts(UUID); } }
      set { unsafe { InternalCalls.CanvasGroup_SetBlocksRaycasts(UUID, value); } }
    }

    /// <summary>Whether settings of groups further up are ignored.</summary>
    public bool IgnoreParentGroups
    {
      get { unsafe { return InternalCalls.CanvasGroup_GetIgnoreParentGroups(UUID); } }
      set { unsafe { InternalCalls.CanvasGroup_SetIgnoreParentGroups(UUID, value); } }
    }

  } // class CanvasGroup

} // namespace Sbx.Core.UI
