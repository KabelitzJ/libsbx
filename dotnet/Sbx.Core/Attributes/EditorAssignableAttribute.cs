using System;

namespace Sbx.Core.Attributes
{

  /// <summary>Marks a type as assignable in the editor.</summary>
	[AttributeUsage(AttributeTargets.Class, AllowMultiple = false, Inherited = true)]
  public class EditorAssignableAttribute : Attribute
  {
    
  } // class EditorAssignableAttribute

} // namespace Sbx.Attributes
