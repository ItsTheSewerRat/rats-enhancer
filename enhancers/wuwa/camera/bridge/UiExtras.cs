// SPDX-License-Identifier: MIT
using System;
using System.Collections;
using System.Reflection;
using System.Runtime.InteropServices;
using E = System.Linq.Expressions.Expression;

namespace WuWaEnhancer {
  // Presentation-only readers. Resolve named fields once; never alter input handling.
  internal static class UiExtras {
    private static Func<object, object> panelRoot, centerPanel, trackedView;
    private static Func<object, IDictionary> tracked;
    private static Func<object> navigation,playtimeReminder;
    private static Func<object, IDictionary>[] keyMaps;
    private static Func<object, IntPtr> pointer;
    private static Type[] promptTypes;
    private static Func<object,string> promptPath;
    private static Func<object,object>[] shortcuts;
    private static Func<object> navigationManager;
    private static Func<object,IEnumerable> panels,hotKeyItems,hotKeyComponents;
    private static Func<object,IEnumerable> handles;
    private static Func<object,IEnumerable>[] pendingPanels;
    private static int quest;
    private static Func<object, T> Field<T>(Type type, string name) {
      FieldInfo field = null;
      for (var owner = type; owner != null && field == null; owner = owner.BaseType)
        field = owner.GetField(name, BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly);
      if (field == null) throw new MissingFieldException(type.FullName, name);
      var value = E.Parameter(typeof(object));
      return E.Lambda<Func<object,T>>(E.Convert(E.Field(E.Convert(value,field.DeclaringType),field),typeof(T)),value).Compile();
    }
    private static Func<object,IEnumerable> FieldValues(Type type,string name) {
      var field=type.GetField(name,BindingFlags.Instance|BindingFlags.NonPublic|BindingFlags.Public);
      if(field==null)throw new MissingFieldException(type.FullName,name);
      var value=E.Parameter(typeof(object));
      return E.Lambda<Func<object,IEnumerable>>(E.Convert(E.Property(E.Field(E.Convert(value,type),field),"Values"),typeof(IEnumerable)),value).Compile();
    }
    internal static Func<object> ViewReader(Type manager,Type type,string name) {
      var getView=manager.GetMethod("GetViewByName",BindingFlags.Instance|BindingFlags.Public|BindingFlags.NonPublic);
      var viewName=getView.GetParameters()[0].ParameterType;
      var instance=manager.GetField("_instance",BindingFlags.Static|BindingFlags.NonPublic);
      var named=viewName.GetField(name,BindingFlags.Static|BindingFlags.Public);
      var owner=E.Variable(manager);
      return E.Lambda<Func<object>>(E.Block(new[]{owner},E.Assign(owner,E.Field(null,instance)),
          E.Condition(E.Equal(owner,E.Constant(null,manager)),E.Constant(null,typeof(object)),
              E.Convert(E.TypeAs(E.Call(owner,getView,E.Constant(named.GetValue(null),viewName)),type),typeof(object))))).Compile();
    }
    public static void Build(Type manager) {
      var assembly = manager.Assembly;
      var panel = assembly.GetType("CSharpScript.Game.Ui.UiPanelBase", true);
      panelRoot = Field<object>(panel,"RootItem");
      pointer = UiRoots.NativePointerReader(panel.GetMethod("GetRootItem").ReturnType);
      const BindingFlags flags = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance;
      try {StoryUi.Build(manager);} catch {}
      // The marquee view is shared with announcements. Match both the current
      // model and the displayed message before exposing its visual root.
      try {
        var model=assembly.GetType("MarqueeModel",true);
        var data=assembly.GetType("MarqueeData",true);
        var view=assembly.GetType("MarqueeView",true);
        var instance=E.Lambda<Func<object>>(E.Field(null,model.GetField("_Instance",BindingFlags.NonPublic|BindingFlags.Static))).Compile();
        var current=Field<object>(model,"CurMarqueeInternal");
        var client=Field<bool>(data,"IsClientMarquee");
        var local=Field<bool>(data,"UseLocalTextKey");
        var id=Field<string>(data,"Id");
        var key=Field<string>(data,"LocalTextKey");
        var displayed=Field<object>(view,"CurrentMarqueeData");
        var getView=ViewReader(manager,view,"MarqueeView");
        playtimeReminder=()=>{
          var owner=instance();
          var message=owner==null?null:current(owner);
          if(message==null || !client(message) || !local(message) ||
              id(message)!="HealthTip" || key(message)!="HealthyTips_text")return null;
          var banner=getView();
          return banner!=null && ReferenceEquals(displayed(banner),message)?panelRoot(banner):null;
        };
      } catch {playtimeReminder=null;}
      // Named component slots identify the controller icons, not their position.
      try {
        var pad=assembly.GetType("CSharpScript.Game.Module.BattleUi.Views.GamepadTopPanel",true);
        var child=pad.GetNestedType("EChildType",BindingFlags.NonPublic);
        var get=pad.GetMethod("GetItem",flags,null,new[]{typeof(int)},null);
        var names=new[]{"ActivityRedDotItem","AdventureRedDotItem","GachaRedDotItem","BattlePassRedDotItem","DirectTrainProItem","EntitySequenceButtonRoot"};
        var readers=new Func<object,object>[names.Length];
        for(int i=0;i<names.Length;++i) {
          var value=E.Parameter(typeof(object));
          readers[i]=E.Lambda<Func<object,object>>(E.Convert(E.Call(E.Convert(value,pad),get,
              E.Constant(Convert.ToInt32(Enum.Parse(child,names[i])))),typeof(object)),value).Compile();
        }
        shortcuts=readers;
      } catch {shortcuts=null;}
      try {
        var model = assembly.GetType("UiNavigationModel",true);
        navigation = E.Lambda<Func<object>>(E.Convert(E.Field(null,model.GetField("_Instance",BindingFlags.Static | BindingFlags.NonPublic)),typeof(object))).Compile();
        keyMaps = new[]{Field<IDictionary>(model,"ActionNameHotKeyComponentMap"),Field<IDictionary>(model,"AxisNameHotKeyComponentMap")};
        promptTypes = new Type[4];
        var names = new[]{"PlotMoveForwardComponent","PlotMoveRightComponent","PlotZoomComponent","PlotNextPageComponent"};
        for(int i=0;i<names.Length;++i)promptTypes[i]=assembly.GetType("CSharpScript.Game.Module.UiNavigation."+names[i],true);
        promptPath=Field<string>(assembly.GetType("CSharpScript.Game.Module.UiNavigation.HotKeyComponent",true),"FullPath");
      } catch {navigation=null;}
      // Panel-owned components exist before the input action/axis maps are
      // refreshed at conversation start. Read that ownership directly as well.
      try {
        var model=assembly.GetType("UiNavigationViewManager",true);
        var get=model.GetMethod("GetCurrentViewHandle",flags);
        navigationManager=E.Lambda<Func<object>>(E.Convert(E.Field(null,model.GetField("_instance",BindingFlags.Static|BindingFlags.NonPublic)),typeof(object))).Compile();
        handles=FieldValues(model,"NavigationViewMap");
        pendingPanels=new[]{FieldValues(model,"CacheInsertPanelConfigMap"),FieldValues(model,"CacheInsertPopPanelConfigMap")};
        var value=E.Parameter(typeof(object));
        panels=E.Lambda<Func<object,IEnumerable>>(E.Convert(E.Property(E.Call(E.Convert(value,get.ReturnType),get.ReturnType.GetMethod("GetPanelConfigMap",flags)),"Values"),typeof(IEnumerable)),value).Compile();
        hotKeyItems=Field<IEnumerable>(assembly.GetType("TsUiNavigationPanelConfig",true),"HotKeyItemSet");
        var item=assembly.GetType("CSharpScript.Game.Module.UiNavigation.HotKeyItem",true);
        hotKeyComponents=E.Lambda<Func<object,IEnumerable>>(E.Convert(E.Call(E.Convert(value,item),item.GetMethod("GetHotKeyComponentArray",flags)),typeof(IEnumerable)),value).Compile();
      } catch {navigationManager=null;}
      try {
        var view = assembly.GetType("CSharpScript.Game.Module.BattleUi.Views.BattleView",true);
        var center = assembly.GetType("CSharpScript.Game.Module.BattleUi.Views.CenterPanel",true);
        var value = E.Parameter(typeof(object));
        centerPanel = E.Lambda<Func<object,object>>(E.TypeAs(E.Call(E.Convert(value,view),view.GetMethod("GetPanel",flags),
            E.Constant(Convert.ToInt32(Enum.Parse(view.GetNestedType("EChildType",BindingFlags.NonPublic),"CenterPanel")))),center),value).Compile();
        trackedView = Field<object>(center,"TrackedMarksView");
        tracked = Field<IDictionary>(assembly.GetType("CSharpScript.Game.Module.BattleUi.Views.TrackedMarksView",true),"TrackedMarks");
        quest = Convert.ToInt32(Enum.Parse(assembly.GetType("ETrackSource",true),"Quest"));
      } catch {centerPanel=null;}
    }
    private static void Add(IntPtr output,int capacity,ref int count,object root,int action) {
      if(root==null)return;
      var address=pointer(root);if(address==IntPtr.Zero)return;
      for(int i=0;i<count;++i)if(Marshal.ReadIntPtr(output,i*32)==address)return;
      if(count>=capacity)throw new InvalidOperationException("UI sample capacity");
      Marshal.WriteIntPtr(output,count*32,address);Marshal.WriteInt32(output,count*32+8,action);++count;
    }
    private static void ReadPanelPrompts(object panel,IntPtr output,int capacity,ref int count,ref int visited) {
      if(panel==null)return;
      if(++visited>1024 || count>=capacity)throw new InvalidOperationException("UI sample budget");
      var items=hotKeyItems(panel);if(items==null)return;
      foreach(var item in items) {
        if(++visited>1024 || count>=capacity)throw new InvalidOperationException("UI sample budget");
        var components=hotKeyComponents(item);if(components==null)continue;
        bool cameraGroup=true,hasCamera=false;
        foreach(var component in components) {
          if(++visited>1024)throw new InvalidOperationException("UI sample budget");
          if(component==null)continue;
          bool camera=false;
          for(int i=0;i<3;++i)camera|=promptTypes[i].IsInstanceOfType(component);
          hasCamera|=camera;cameraGroup&=camera;
        }
        // MultipleHotKeyItem owns the combined label/icon as well as its
        // per-axis children. The combined prompt is not an input component.
        if(cameraGroup && hasCamera) {
          Add(output,capacity,ref count,panelRoot(item),8);
          continue;
        }
        foreach(var component in components) {
          if(++visited>1024 || count>=capacity)throw new InvalidOperationException("UI sample budget");
          for(int i=0;i<promptTypes.Length;++i)if(promptTypes[i].IsInstanceOfType(component)) {
            Add(output,capacity,ref count,panelRoot(component),i==3?9:8);break;
          }
        }
      }
    }
    public static int Read(IntPtr output,int capacity,object view,object pad) {
      if(panelRoot==null || pointer==null)return 0; // Optional metadata was not available at binding time.
      int count=StoryUi.Read(output,capacity);
      if(count<0)return -1;
      bool complete=true;
      if(playtimeReminder!=null)try {
        Add(output,capacity,ref count,playtimeReminder(),23);
      } catch { } // A retired banner must not retain ownership of the next message.
      try {if(pad!=null)Add(output,capacity,ref count,panelRoot(pad),7);} catch {complete=false;}
      if(pad!=null && shortcuts!=null)for(int i=0;i<shortcuts.Length;++i)
        try {Add(output,capacity,ref count,shortcuts[i](pad),12+i);} catch {complete=false;}
      try {
        var manager=navigationManager==null?null:navigationManager();
        if(manager!=null && promptTypes!=null) {
          int visited=0;
          // Focus can still belong to gameplay while the dialogue panel is
          // already drawing. Include registered and queued panel ownership.
          foreach(var pending in pendingPanels)foreach(var panel in pending(manager)) {
            if(visited>=1024 || count>=capacity)throw new InvalidOperationException("UI sample budget");
            ReadPanelPrompts(panel,output,capacity,ref count,ref visited);
          }
          foreach(var handle in handles(manager)) {
            if(++visited>1024)throw new InvalidOperationException("UI sample budget");
            foreach(var panel in panels(handle)) {
              if(visited>=1024 || count>=capacity)throw new InvalidOperationException("UI sample budget");
              ReadPanelPrompts(panel,output,capacity,ref count,ref visited);
            }
          }
        }
      } catch {complete=false;}
      try {
        var model=navigation==null?null:navigation();
        if(model!=null) {
          int visited=0;
          foreach(var map in keyMaps)foreach(DictionaryEntry pair in map(model)) {
            if(++visited>512)return -1;
            foreach(var component in (IEnumerable)pair.Value) {
              if(++visited>1024)return -1;
              int action=0;
              for(int i=0;i<promptTypes.Length;++i)if(promptTypes[i].IsInstanceOfType(component))action=i==3?9:8;
              // FullPath is captured by the game from the native LGUI actor.
              // Only story-owned prompts are eligible for the generic button group.
              if(action==0) {
                var path=promptPath(component);
                if(path!=null && (path.Contains("/PC_UiView_Plot/") || path.Contains("/UiView_Plot/")))action=StoryUi.PromptAction(component);
              }
              if(action!=0)Add(output,capacity,ref count,panelRoot(component),action);
            }
          }
        }
      } catch {complete=false;}
      try {
        var center=view==null || centerPanel==null?null:centerPanel(view);
        var markers=center==null?null:trackedView(center);
        var groups=markers==null?null:tracked(markers);
        var quests=groups==null?null:groups[quest] as IDictionary;
        if(quests!=null && quests.Count>64)return -1;
        if(quests!=null && quests.Count<=64)foreach(DictionaryEntry pair in quests)
          Add(output,capacity,ref count,panelRoot(pair.Value),10);
      } catch {complete=false;}
      return complete?count:-1;
    }
  }
}
