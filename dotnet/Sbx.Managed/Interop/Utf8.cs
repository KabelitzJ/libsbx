using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;

namespace Sbx.Managed.Interop
{

  /**
   * A string argument as an internal call receives it (managed::utf8_view): borrowed, null-terminated UTF-8, valid only during the call.
   * Only Utf8Arg creates one.
   */
  [StructLayout(LayoutKind.Sequential)]
  public readonly unsafe struct Utf8View
  {
    internal readonly byte* Data;

    internal Utf8View(byte* data)
    {
      Data = data;
    }
  }

  /**
   * The buffer an internal call writes a string result into (managed::utf8_buffer).
   * Only Utf8Result creates one.
   */
  [StructLayout(LayoutKind.Sequential)]
  public readonly unsafe struct Utf8Buffer
  {
    internal readonly byte* Data;
    internal readonly int Capacity;

    internal Utf8Buffer(byte* data, int capacity)
    {
      Data = data;
      Capacity = capacity;
    }
  }

  /**
   * Encodes a string argument as null-terminated UTF-8 for one internal call.
   * Short strings go into the caller's stack buffer; longer ones into a pinned array the GC reclaims, so there's nothing to free.
   *
   *   var utf8Name = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
   *   InternalCalls.Animator_SetFloat(UUID, utf8Name.View, value);
   */
  public unsafe ref struct Utf8Arg
  {
    public const int StackSize = 256;

    private readonly Span<byte> _bytes;

    public Utf8Arg(string? value, Span<byte> stack)
    {
      if (value == null)
      {
        _bytes = default;
        return;
      }

      var length = Encoding.UTF8.GetByteCount(value);

      _bytes = length < stack.Length ? stack : GC.AllocateUninitializedArray<byte>(length + 1, pinned: true);

      Encoding.UTF8.GetBytes(value, _bytes);
      _bytes[length] = 0;
    }

    /** The view to pass; null for a null string, which the engine reads as empty. */
    public Utf8View View => new((byte*)Unsafe.AsPointer(ref MemoryMarshal.GetReference(_bytes)));
  }

  /**
   * Receives a string result from an internal call that writes into a Utf8Buffer and returns the string's full length.
   * It starts in the caller's stack buffer and grows into a pinned array when the engine reports a longer string.
   *
   *   var result = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
   *   while (!result.Fits(InternalCalls.Animator_GetLayerStateName(UUID, layer, result.Buffer))) { }
   *   return result.ToString();
   */
  public unsafe ref struct Utf8Result
  {
    public const int StackSize = 256;

    private Span<byte> _bytes;
    private int _length;

    public Utf8Result(Span<byte> stack)
    {
      _bytes = stack;
      _length = 0;
    }

    /** The buffer to pass to the call. */
    public Utf8Buffer Buffer => new((byte*)Unsafe.AsPointer(ref MemoryMarshal.GetReference(_bytes)), _bytes.Length);

    /** Takes the length the call returned; false means the buffer was too small and has grown, so make the call again. */
    public bool Fits(int length)
    {
      _length = Math.Max(length, 0);

      if (_length <= _bytes.Length)
      {
        return true;
      }

      _bytes = GC.AllocateUninitializedArray<byte>(_length, pinned: true);

      return false;
    }

    public override string ToString() => Encoding.UTF8.GetString(_bytes[.._length]);
  }

} // namespace Sbx.Managed.Interop
