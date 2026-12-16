namespace Sbx.Core
{

  /// <summary>
  /// Base of everything that can sit on a <see cref="Node"/>: engine components and scripts (<see cref="Behavior"/>).
  /// A component value only refers to its node, the data lives in the engine.
  /// </summary>
  public abstract class Component
  {

    /// <summary>The id of the node this component belongs to, 0 while a script is still being constructed.</summary>
    protected internal ulong UUID { get; internal set; }

  }

} // namespace Sbx.Core
