using Sbx.Core;
using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core.UI
{

  /// <summary>A tinted rectangle or sprite, placed by a RectTransform on the same node.</summary>
  public class UIImage : Component
  {

    /// <summary>Color multiplied with the sprite.</summary>
    public Color Tint
    {
      get { unsafe { Color value; InternalCalls.UIImage_GetTint(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIImage_SetTint(UUID, &value); } }
    }

    /// <summary>Assigns a texture to draw.</summary>
    /// <param name="path">Path relative to the assets directory.</param>
    public void LoadSprite(string path)
    {
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.UIImage_LoadSprite(UUID, pathUtf8.View); }
    }

  } // class UIImage

} // namespace Sbx.Core.UI
