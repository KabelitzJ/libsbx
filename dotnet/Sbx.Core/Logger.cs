using Sbx.Managed.Interop;

namespace Sbx.Core
{

  public static class Logger
  {
    internal enum Level
    {
      Trace = 1 << 0,
      Debug = 1 << 1,
      Info = 1 << 2,
      Warn = 1 << 3,
      Error = 1 << 4,
      Critical = 1 << 5
    }

    public static void Trace(string format, params object?[] parameters)
		{
			var messageUtf8 = new Utf8Arg(string.Format(format, parameters), stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Trace, messageUtf8.View); }
		}

		public static void Debug(string format, params object?[] parameters)
		{
			var messageUtf8 = new Utf8Arg(string.Format(format, parameters), stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Debug, messageUtf8.View); }
		}

		public static void Info(string format, params object?[] parameters)
		{
			var messageUtf8 = new Utf8Arg(string.Format(format, parameters), stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Info, messageUtf8.View); }
		}

		public static void Warn(string format, params object?[] parameters)
		{
			var messageUtf8 = new Utf8Arg(string.Format(format, parameters), stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Warn, messageUtf8.View); }
		}

		public static void Error(string format, params object?[] parameters)
		{
			var messageUtf8 = new Utf8Arg(string.Format(format, parameters), stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Error, messageUtf8.View); }
		}

		public static void Critical(string format, params object?[] parameters)
		{
			var messageUtf8 = new Utf8Arg(string.Format(format, parameters), stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Critical, messageUtf8.View); }
		}

		public static void Trace(object value)
		{
			var messageUtf8 = new Utf8Arg(value != null ? value.ToString() : "[null]", stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Trace, messageUtf8.View); }
		}

		public static void Debug(object value)
		{
			var messageUtf8 = new Utf8Arg(value != null ? value.ToString() : "[null]", stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Debug, messageUtf8.View); }
		}

		public static void Info(object value)
		{
			var messageUtf8 = new Utf8Arg(value != null ? value.ToString() : "[null]", stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Info, messageUtf8.View); }
		}

		public static void Warn(object value)
		{
			var messageUtf8 = new Utf8Arg(value != null ? value.ToString() : "[null]", stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Warn, messageUtf8.View); }
		}

		public static void Error(object value)
		{
			var messageUtf8 = new Utf8Arg(value != null ? value.ToString() : "[null]", stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Error, messageUtf8.View); }
		}

		public static void Critical(object value)
		{
			var messageUtf8 = new Utf8Arg(value != null ? value.ToString() : "[null]", stackalloc byte[Utf8Arg.StackSize]);
			unsafe { InternalCalls.Log_LogMessage(Level.Critical, messageUtf8.View); }
		}
  }

} // namespace Sbx.Core

