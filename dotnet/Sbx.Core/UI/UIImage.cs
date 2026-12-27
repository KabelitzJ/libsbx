using Sbx.Core;
using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core.UI
{

  /// <summary>How an image fills its rectangle.</summary>
  public enum ImageType : uint
  {
    /// <summary>The whole image is drawn.</summary>
    Simple,
    /// <summary>Drawn from the left, or from the right when reversed, as far as the fill amount.</summary>
    FilledHorizontal,
    /// <summary>Drawn from the bottom, or from the top when reversed, as far as the fill amount.</summary>
    FilledVertical,
    /// <summary>Drawn in a sweep around the center that starts at the top and runs clockwise, or counter clockwise when reversed.</summary>
    FilledRadial,
    /// <summary>The border and the corners keep their size, and only the edges and the middle stretch.</summary>
    Sliced
  }

  /// <summary>A tinted rectangle or sprite, placed by a RectTransform on the same node.</summary>
  public class UIImage : Component
  {

    /// <summary>Color multiplied with the sprite.</summary>
    public Color Tint
    {
      get { unsafe { Color value; InternalCalls.UIImage_GetTint(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIImage_SetTint(UUID, &value); } }
    }

    /// <summary>
    /// The part of the sprite that is drawn, as the two corners (u0, v0, u1, v1) in texture coordinates with v0 at the top, for example one cell of an icon atlas.
    /// Swapping u0 and u1 mirrors the image.
    /// </summary>
    public Vector4 UvRect
    {
      get { unsafe { Vector4 value; InternalCalls.UIImage_GetUvRect(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIImage_SetUvRect(UUID, &value); } }
    }

    /// <summary>How the image fills its rectangle.</summary>
    public ImageType Type
    {
      get { unsafe { return (ImageType)InternalCalls.UIImage_GetType(UUID); } }
      set { unsafe { InternalCalls.UIImage_SetType(UUID, (uint)value); } }
    }

    /// <summary>How much of the image is drawn for the filled types, 0 to 1.</summary>
    public float FillAmount
    {
      get { unsafe { float value; InternalCalls.UIImage_GetFillAmount(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIImage_SetFillAmount(UUID, value); } }
    }

    /// <summary>Fills from the right, from the top, or counter clockwise instead of from the left, from the bottom, or clockwise.</summary>
    public bool FillReverse
    {
      get { unsafe { return InternalCalls.UIImage_GetFillReverse(UUID); } }
      set { unsafe { InternalCalls.UIImage_SetFillReverse(UUID, value); } }
    }

    /// <summary>Width of the left, top, right and bottom border on the canvas, for the sliced type. Borders that don't fit shrink.</summary>
    public Vector4 Border
    {
      get { unsafe { Vector4 value; InternalCalls.UIImage_GetBorder(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIImage_SetBorder(UUID, &value); } }
    }

    /// <summary>The same four borders in the sprite, as shares of <see cref="UvRect"/> from 0 to 1.</summary>
    public Vector4 BorderUv
    {
      get { unsafe { Vector4 value; InternalCalls.UIImage_GetBorderUv(UUID, &value); return value; } }
      set { unsafe { InternalCalls.UIImage_SetBorderUv(UUID, &value); } }
    }

    /// <summary>Assigns a texture to draw.</summary>
    /// <param name="path">Path relative to the assets directory.</param>
    public void LoadSprite(string path)
    {
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.UIImage_LoadSprite(UUID, pathUtf8.View); }
    }

    /// <summary>Assigns a texture that is already loaded, so many images can share one atlas without loading it by path each time.</summary>
    /// <param name="texture">The texture, or null to draw a plain rectangle.</param>
    public void SetSprite(Texture2D? texture)
    {
      unsafe { InternalCalls.UIImage_SetSprite(UUID, texture?.UUID ?? 0UL); }
    }

  } // class UIImage

} // namespace Sbx.Core.UI
