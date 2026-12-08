namespace Sbx.Core
{

  /** What every GPU texture shares: Texture2D and RenderTexture both go wherever a Texture is taken. */
  public abstract class Texture
  {

    public ulong UUID { get; }

    protected Texture(ulong uuid)
    {
      UUID = uuid;
    }

  } // class Texture

} // namespace Sbx.Core
