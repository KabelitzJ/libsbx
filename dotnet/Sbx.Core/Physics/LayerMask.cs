namespace Sbx.Core.Physics
{

  /// <summary>A set of layers, one bit per layer index.</summary>
  public struct LayerMask
  {

    /// <summary>The bits.</summary>
    public uint Value;

    /// <summary>Creates a mask from raw bits.</summary>
    /// <param name="value">The bits.</param>
    public LayerMask(uint value)
    {
      Value = value;
    }

    /// <summary>All layers.</summary>
    public static LayerMask Everything => new LayerMask(0xFFFFFFFFu);

    /// <summary>No layers.</summary>
    public static LayerMask Nothing => new LayerMask(0u);

    /// <summary>A mask with one layer.</summary>
    /// <param name="layer">Layer index, 0 to 31.</param>
    /// <returns>The mask.</returns>
    public static LayerMask FromLayer(int layer) => new LayerMask(1u << layer);

    /// <summary>Whether the mask contains a layer.</summary>
    /// <param name="layer">Layer index, 0 to 31.</param>
    /// <returns>True if it does.</returns>
    public readonly bool Test(int layer) => (Value & (1u << layer)) != 0u;

    /// <summary>Adds a layer to the mask.</summary>
    /// <param name="layer">Layer index, 0 to 31.</param>
    public void Set(int layer) => Value |= (1u << layer);

    /// <summary>Removes a layer from the mask.</summary>
    /// <param name="layer">Layer index, 0 to 31.</param>
    public void Clear(int layer) => Value &= ~(1u << layer);

  } // struct LayerMask
} // namespace Sbx.Core.Physics
