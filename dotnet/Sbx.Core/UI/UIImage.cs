using Sbx.Core;
using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core.UI
{

  /**
   * A tinted rectangle (needs a RectTransform on the same node to be placed). Native canvas_module
   * already draws a texture (canvas::ui_image::sprite) when one is assigned -- from script, use
   * LoadSprite; assigning one at author time is also already exposed in the editor's UI Image
   * inspector section, no scripting needed for that case.
   */
  public class UIImage : Component
  {

    public Color Tint
    {
      get { unsafe { Color value; InternalCalls.UIImage_GetTint(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIImage_SetTint(UUID, &value); } }
    }

    public void LoadSprite(string path)
    {
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.UIImage_LoadSprite(UUID, pathUtf8.View); }
    }

  } // class UIImage

} // namespace Sbx.Core.UI
