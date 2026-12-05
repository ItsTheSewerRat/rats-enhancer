// SPDX-License-Identifier: MIT
using System;
using System.Collections;
using System.Reflection;
using System.Runtime.InteropServices;
using E = System.Linq.Expressions.Expression;

namespace WuWaEnhancer {
  public static class CombatUi {
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate int Reader(IntPtr entries, int capacity);
    private static readonly Reader callback = Read;
    private static Func<object> currentView;
    private static Func<object, object>[] panels;
    private static Func<object, IList>[] buttons;
    private static Func<object, object> data, root, texture, sprite;
    private static Func<object, string> action;
    private static Func<object, IntPtr> pointer;
    private static Type skillType, dataType;

    // Resolve once, then use compiled field access without per-tick reflection.
    private static Func<object, T> Field<T>(Type type, string name) {
      FieldInfo field = null;
      for (var owner = type; owner != null && field == null; owner = owner.BaseType)
        field = owner.GetField(name, BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.DeclaredOnly);
      if (field == null) throw new MissingFieldException(type.FullName, name);
      var value = E.Parameter(typeof(object));
      return E.Lambda<Func<object, T>>(E.Convert(E.Field(E.Convert(value, field.DeclaringType), field), typeof(T)), value).Compile();
    }
    public static IntPtr Build(Type manager) {
      try { return BuildCore(manager); } catch { return IntPtr.Zero; }
    }
    private static IntPtr BuildCore(Type manager) {
      if (manager?.FullName != "CSharpScript.Game.Ui.UiManager") return IntPtr.Zero;
      var assembly = manager.Assembly;
      var view = assembly.GetType("CSharpScript.Game.Module.BattleUi.Views.BattleView", true);
      var keyboard = assembly.GetType("CSharpScript.Game.Module.BattleUi.Views.SkillButtonPanel", true);
      var gamepad = assembly.GetType("CSharpScript.Game.Module.BattleUi.Views.GamepadSkillButtonPanel", true);
      skillType = assembly.GetType("CSharpScript.Game.Module.BattleUi.Views.BattleSkillItem", true);
      dataType = assembly.GetType("CSharpScript.Game.Module.SkillButtonUi.SkillButtonData", true);
      var getView = manager.GetMethod("GetViewByName", BindingFlags.Instance | BindingFlags.Public);
      if (getView == null || getView.GetParameters().Length != 1) return IntPtr.Zero;
      var viewName = getView.GetParameters()[0].ParameterType;
      var instance = manager.GetField("_instance", BindingFlags.Static | BindingFlags.NonPublic);
      var battleView = viewName.GetField("BattleView", BindingFlags.Public | BindingFlags.Static);
      if (instance == null || instance.FieldType != manager || viewName.FullName != "CSharpScript.Game.Ui.EUiViewName"
          || battleView == null || battleView.FieldType != viewName) return IntPtr.Zero;
      var owner = E.Variable(manager);
      currentView = E.Lambda<Func<object>>(E.Block(new[] { owner }, E.Assign(owner, E.Field(null, instance)),
          E.Condition(E.Equal(owner, E.Constant(null, manager)), E.Constant(null, typeof(object)),
              E.Convert(E.TypeAs(E.Call(owner, getView, E.Constant(battleView.GetValue(null), viewName)), view), typeof(object))))).Compile();
      panels = new[] { Field<object>(view, "SkillButtonPanel"), Field<object>(view, "GamepadSkillButtonPanel") };
      buttons = new[] { Field<IList>(keyboard, "BattleSkillItemList"), Field<IList>(gamepad, "BattleSkillItemList") };
      data = Field<object>(skillType, "SkillButtonData");
      root = Field<object>(skillType, "ParentItem");
      var textureField = skillType.GetField("SkillTexture", BindingFlags.Instance | BindingFlags.NonPublic);
      var spriteField = skillType.GetField("SkillSprite", BindingFlags.Instance | BindingFlags.NonPublic);
      if (textureField?.FieldType.FullName != "UnrealEngine.UUITexture"
          || spriteField?.FieldType.FullName != "UnrealEngine.UUISprite") return IntPtr.Zero;
      texture = Field<object>(skillType, "SkillTexture");
      sprite = Field<object>(skillType, "SkillSprite");
      var actionField = dataType.GetField("ActionType", BindingFlags.NonPublic | BindingFlags.Instance);
      if (actionField == null || actionField.FieldType.FullName != "CSharpScript.Game.Input.EInputAction") return IntPtr.Zero;
      var name = actionField.FieldType.GetField("Name", BindingFlags.Instance | BindingFlags.Public);
      if (name == null || name.FieldType != typeof(string)) return IntPtr.Zero;
      var item = E.Parameter(typeof(object));
      action = E.Lambda<Func<object, string>>(E.Field(E.Field(E.Convert(item, dataType), actionField), name), item).Compile();
      var rootField = skillType.GetField("ParentItem", BindingFlags.NonPublic | BindingFlags.Instance);
      if (rootField == null || rootField.FieldType.FullName != "UnrealEngine.UUIItem") return IntPtr.Zero;
      pointer = UiRoots.NativePointerReader(rootField.FieldType);
      return Marshal.GetFunctionPointerForDelegate(callback);
    }
    private static readonly Reader menuCallback = ReadMenu;
    private static Func<object, object> topPanel, gamepadTop, homeButton, buttonRoot, phoneRoot;
    private static Func<object, IntPtr> menuPointer;
    public static IntPtr BuildMenu(Type manager) {
      if (currentView == null || manager?.FullName != "CSharpScript.Game.Ui.UiManager") return IntPtr.Zero;
      var assembly = manager.Assembly;
      var view = assembly.GetType("CSharpScript.Game.Module.BattleUi.Views.BattleView", true);
      var top = assembly.GetType("CSharpScript.Game.Module.BattleUi.Views.TopPanel", true);
      var pad = assembly.GetType("CSharpScript.Game.Module.BattleUi.Views.GamepadTopPanel", true);
      const BindingFlags flags = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance;
      var child = view.GetNestedType("EChildType", BindingFlags.NonPublic);
      var padChild = pad.GetNestedType("EChildType", BindingFlags.NonPublic);
      if (child == null || !child.IsEnum || padChild == null || !padChild.IsEnum) return IntPtr.Zero;
      var getPanel = view.GetMethod("GetPanel", flags, null, new[] { typeof(int) }, null);
      var getButton = pad.GetMethod("GetButton", flags, null, new[] { typeof(int) }, null);
      var getPhone = view.GetMethod("GetTopPanelPhoneMsgButtonItem", flags, null, Type.EmptyTypes, null);
      if (getPanel == null || getButton == null || getPhone == null) return IntPtr.Zero;
      var rootProperty = getButton.ReturnType.GetProperty("RootUIComp", flags);
      if (rootProperty == null || getPhone.ReturnType.FullName != "UnrealEngine.UUIItem"
          || !rootProperty.PropertyType.IsGenericType
          || rootProperty.PropertyType.GetGenericTypeDefinition().FullName != "UnrealEngine.TWeakObjectPtr`1"
          || rootProperty.PropertyType.GetGenericArguments()[0] != getPhone.ReturnType) return IntPtr.Zero;
      MethodInfo resolveRoot = null;
      foreach (var method in rootProperty.PropertyType.GetMethods(BindingFlags.Public | BindingFlags.Static))
        if (method.Name == "op_Implicit" && method.ReturnType == getPhone.ReturnType
            && method.GetParameters().Length == 1 && method.GetParameters()[0].ParameterType == rootProperty.PropertyType) {
          if (resolveRoot != null) return IntPtr.Zero;
          resolveRoot = method;
        }
      if (resolveRoot == null) return IntPtr.Zero;
      var value = E.Parameter(typeof(object));
      topPanel = E.Lambda<Func<object, object>>(E.TypeAs(E.Call(E.Convert(value, view), getPanel,
          E.Constant(Convert.ToInt32(Enum.Parse(child, "TopPanel")))), top), value).Compile();
      gamepadTop = Field<object>(top, "GamepadTopPanel");
      homeButton = E.Lambda<Func<object, object>>(E.Convert(E.Call(E.Convert(value, pad), getButton,
          E.Constant(Convert.ToInt32(Enum.Parse(padChild, "HomeButton")))), typeof(object)), value).Compile();
      buttonRoot = E.Lambda<Func<object, object>>(E.Convert(E.Call(resolveRoot, E.Property(E.Convert(value, getButton.ReturnType), rootProperty)), typeof(object)), value).Compile();
      phoneRoot = E.Lambda<Func<object, object>>(E.Convert(E.Call(E.Convert(value, view), getPhone), typeof(object)), value).Compile();
      menuPointer = UiRoots.NativePointerReader(getPhone.ReturnType);
      try {UiExtras.Build(manager);} catch {}
      return Marshal.GetFunctionPointerForDelegate(menuCallback);
    }
    private static int ReadMenu(IntPtr output, int capacity) {
      if (output == IntPtr.Zero || capacity < 2) return -1;
      try {
        var view = currentView();
        int count = 0;
        var top = view==null?null:topPanel(view);
        var pad = top == null ? null : gamepadTop(top);
        var button = pad == null ? null : homeButton(pad);
        var home = button == null ? null : buttonRoot(button);
        if (home != null) {
          var address = menuPointer(home);
          if (address != IntPtr.Zero) {Marshal.WriteIntPtr(output, 0, address);Marshal.WriteInt32(output, 8, 5);++count;}
        }
        var phone = view==null?null:phoneRoot(view);
        if (phone != null) {
          var address = menuPointer(phone);
          if (address != IntPtr.Zero) {Marshal.WriteIntPtr(output, count * 32, address);Marshal.WriteInt32(output, count * 32 + 8, 6);++count;}
        }
        int extras=UiExtras.Read(IntPtr.Add(output,count*32),capacity-count,view,pad);
        return extras<0?-1:count+extras;
      } catch {return -1;}
    }
    private static int Read(IntPtr output, int capacity) {
      if (output == IntPtr.Zero || capacity < 1 || capacity > 64) return -1;
      try {
        var view = currentView();
        if (view == null) return -2;
        int count = 0;
        for (int mode = 0; mode < panels.Length; ++mode) {
          var panel = panels[mode](view);
          if (panel == null) continue;
          var list = buttons[mode](panel);
          if (list == null || list.Count > 64) return -1;
          for (int i = 0; i < list.Count; ++i) {
            var item = list[i];
            if (item == null || !skillType.IsInstanceOfType(item)) continue;
            var assigned = data(item);
            if (assigned == null || !dataType.IsInstanceOfType(assigned)) continue;
            int id;
            switch (action(assigned)) {
              case "幻象2": id = 1; break; // Utility action, independent of its physical key.
              case "技能1": id = 2; break;
              case "幻象1": id = 3; break;
              case "大招": id = 4; break;
              default: continue;
            }
            var native = root(item);
            if (native == null) continue;
            var address = pointer(native);
            if (address == IntPtr.Zero) continue;
            if (count == capacity) return -1;
            Marshal.WriteIntPtr(output, count * 32, address);
            Marshal.WriteInt32(output, count * 32 + 8, id);
            // Both components belong to this exact button. Native hover testing
            // selects the active component, including while its parent is hidden.
            var image = texture(item);var glyph = sprite(item);
            Marshal.WriteIntPtr(output, count * 32 + 16, image == null ? IntPtr.Zero : pointer(image));
            Marshal.WriteIntPtr(output, count * 32 + 24, glyph == null ? IntPtr.Zero : pointer(glyph));
            ++count;
          }
        }
        return count;
      } catch {
        return -1;
      }
    }
  }
}
