using Sbx.Core;

namespace Sbx.Core.UI
{

  /// <summary>Clips children to this element's rect.</summary>
  public class UIMask : Component
  {

    /// <summary>Whether the mask's own image is drawn.</summary>
    public bool ShowMaskGraphic
    {
      get { unsafe { return InternalCalls.UIMask_GetShowMaskGraphic(UUID); } }
      set { unsafe { InternalCalls.UIMask_SetShowMaskGraphic(UUID, value); } }
    }

  } // class UIMask

} // namespace Sbx.Core.UI
