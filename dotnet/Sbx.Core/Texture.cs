namespace Sbx.Core
{

  /// <summary>Base of Texture2D and RenderTexture.</summary>
  public abstract class Texture
  {

    /// <summary>The texture's id.</summary>
    public ulong UUID { get; }

    /// <summary>Creates a texture reference.</summary>
    /// <param name="uuid">The id.</param>
    protected Texture(ulong uuid)
    {
      UUID = uuid;
    }

  } // class Texture

} // namespace Sbx.Core
