using System;
using System.Reflection;
using E = System.Linq.Expressions.Expression;
using System.Reflection.Emit;
using System.Runtime.InteropServices;

namespace WuWaEnhancer {
  public static class UiRoots {
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate void Reader(out IntPtr screen, out IntPtr world);
    private static Reader reader;
    private static readonly Reader callback = Read;
    private static void Read(out IntPtr screen, out IntPtr world) {
      screen = world = IntPtr.Zero;
      try { reader(out screen, out world); } catch { screen = world = IntPtr.Zero; }
    }
    internal static Func<object, IntPtr> NativePointerReader(Type rootType) {
      var native = rootType.GetProperty("NativePtr", BindingFlags.Public | BindingFlags.Instance)?.GetGetMethod();
      if (native == null || native.IsStatic || native.GetParameters().Length != 0
          || (native.ReturnType != typeof(IntPtr) && !native.ReturnType.IsPointer)) throw new InvalidOperationException();
      // Emit only the pointer conversion; private field access uses cached expressions.
      var assembly = AssemblyBuilder.DefineDynamicAssembly(new AssemblyName("WuWaEnhancer.UiRootReader"), AssemblyBuilderAccess.Run);
      var type = assembly.DefineDynamicModule("Roots").DefineType("RootPointer", TypeAttributes.Public);
      var method = type.DefineMethod("Get", MethodAttributes.Public | MethodAttributes.Static, typeof(IntPtr), new[] { typeof(object) });
      var il = method.GetILGenerator();
      il.Emit(OpCodes.Ldarg_0); il.Emit(OpCodes.Castclass, rootType);
      il.Emit(OpCodes.Callvirt, native); il.Emit(OpCodes.Conv_I); il.Emit(OpCodes.Ret);
      return (Func<object, IntPtr>)type.CreateTypeInfo().AsType().GetMethod("Get").CreateDelegate(typeof(Func<object, IntPtr>));
    }
    public static IntPtr Build(Type layer) {
      if (layer == null || layer.FullName != "CSharpScript.Game.Ui.UiLayer") return IntPtr.Zero;
      const BindingFlags flags = BindingFlags.Public | BindingFlags.NonPublic;
      var instance = layer.GetField("_instance", flags | BindingFlags.Static);
      var screen = layer.GetField("UiRootItemInternal", flags | BindingFlags.Instance);
      var world = layer.GetField("WorldSpaceUiRootItemInternal", flags | BindingFlags.Instance);
      if (instance == null || instance.FieldType != layer || screen == null || world == null
          || screen.FieldType != world.FieldType || screen.FieldType.FullName != "UnrealEngine.UUIItem") return IntPtr.Zero;
      var native = screen.FieldType.GetProperty("NativePtr", flags | BindingFlags.Instance)?.GetGetMethod(true);
      if (native == null || native.IsStatic || native.GetParameters().Length != 0
          || (native.ReturnType != typeof(IntPtr) && !native.ReturnType.IsPointer)) return IntPtr.Zero;
      var pointer = NativePointerReader(screen.FieldType);
      var owner = E.Variable(layer, "owner");
      var screenOut = E.Parameter(typeof(IntPtr).MakeByRefType(), "screen");
      var worldOut = E.Parameter(typeof(IntPtr).MakeByRefType(), "world");
      var root = E.Variable(screen.FieldType, "root");
      var steps = new System.Collections.Generic.List<System.Linq.Expressions.Expression>();
      steps.Add(E.Assign(owner, E.Field(null, instance)));
      var fields = new[] { screen, world };
      var outputs = new[] { screenOut, worldOut };
      for (int i = 0; i < 2; ++i) {
        steps.Add(E.Assign(root, E.Condition(
            E.Equal(owner, E.Constant(null, layer)),
            E.Constant(null, screen.FieldType), E.Field(owner, fields[i]))));
        steps.Add(E.Assign(outputs[i], E.Condition(
            E.Equal(root, E.Constant(null, screen.FieldType)),
            E.Constant(IntPtr.Zero), E.Invoke(E.Constant(pointer), root))));
      }
      steps.Add(E.Empty());
      reader = E.Lambda<Reader>(E.Block(new[] { owner, root }, steps), screenOut, worldOut).Compile();
      return Marshal.GetFunctionPointerForDelegate(callback);
    }
  }
}
