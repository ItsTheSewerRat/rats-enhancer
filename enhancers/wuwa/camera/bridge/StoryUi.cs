// SPDX-License-Identifier: MIT
using System;
using System.Reflection;
using System.Runtime.InteropServices;
using E = System.Linq.Expressions.Expression;

namespace WuWaEnhancer {
  internal static class StoryUi {
    private static Func<object>[] views;
    private static Func<object> video;
    private static Func<object,object> videoSkip;
    private static Func<object,object>[][] items;
    private static Func<object,IntPtr> pointer;
    private static Func<object,string> buttonTag;
    private static Func<object> currentHandle;
    private static Func<object,string,object> listener;
    private static Func<object,object> listenerRoot;
    private static readonly IntPtr[] buttons=new IntPtr[8];
    private const BindingFlags Members=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance;

    // Both buttons and navigation listeners expose the same validated weak UI root.
    private static Func<object,object> RootReader(Type type) {
      var property=type.GetProperty("RootUIComp",Members);
      if(property==null || !property.PropertyType.IsGenericType
          || property.PropertyType.GetGenericTypeDefinition().FullName!="UnrealEngine.TWeakObjectPtr`1"
          || property.PropertyType.GetGenericArguments()[0].FullName!="UnrealEngine.UUIItem")throw new InvalidOperationException();
      MethodInfo resolve=null;
      foreach(var m in property.PropertyType.GetMethods(BindingFlags.Static|BindingFlags.Public))
        if(m.Name=="op_Implicit" && m.ReturnType.FullName=="UnrealEngine.UUIItem" && m.GetParameters().Length==1
            && m.GetParameters()[0].ParameterType==property.PropertyType){if(resolve!=null)throw new InvalidOperationException();resolve=m;}
      if(resolve==null)throw new InvalidOperationException();
      var value=E.Parameter(typeof(object));
      return E.Lambda<Func<object,object>>(E.Convert(E.Call(resolve,E.Property(E.Convert(value,type),property)),typeof(object)),value).Compile();
    }
    internal static void Build(Type manager) {
      var assembly=manager.Assembly;
      pointer=UiRoots.NativePointerReader(assembly.GetType("CSharpScript.Game.Ui.UiPanelBase",true).GetMethod("GetRootItem").ReturnType);
      try {
        var type=assembly.GetType("VideoView",true);
        var field=type.GetField("SkipButton",Members);
        if(field.FieldType.FullName=="UnrealEngine.UUIButtonComponent") {
          var root=RootReader(field.FieldType);
          var value=E.Parameter(typeof(object));
          var button=E.Lambda<Func<object,object>>(E.Convert(E.Field(E.Convert(value,type),field),typeof(object)),value).Compile();
          videoSkip=v=>{var b=button(v);return b==null?null:root(b);};
          video=UiExtras.ViewReader(manager,type,"VideoView");
        }
      } catch {video=null;}
      views=new Func<object>[2];items=new Func<object,object>[2][];
      for(int n=0;n<2;++n)try {
        var type=assembly.GetType(n==0?"CSharpScript.Game.Module.Plot.PlotView.PlotView":"PlotSubtitleView",true);
        views[n]=UiExtras.ViewReader(manager,type,n==0?"PlotView":"PlotSubtitleView");
        var child=type.GetNestedType("EPlotChildCom",BindingFlags.NonPublic);
        var names=new[]{"BtnSkip","BtnAuto","BtnHide","BtnReview","AutoSelectText"};
        var readers=new Func<object,object>[5];
        for(int i=0;i<5;++i) {
          var get=type.GetMethod(i==4?"GetText":"GetButton",Members,null,new[]{typeof(int)},null);
          var value=E.Parameter(typeof(object));
          var call=E.Call(E.Convert(value,type),get,E.Constant(Convert.ToInt32(Enum.Parse(child,names[i]))));
          var raw=E.Lambda<Func<object,object>>(E.Convert(call,typeof(object)),value).Compile();
          if(i==4)readers[i]=raw;
          else {
            var root=RootReader(get.ReturnType);
            readers[i]=v=>{var button=raw(v);return button==null?null:root(button);};
          }
        }
        items[n]=readers;
      } catch {views[n]=null;items[n]=null;}
      // Use the game's navigation binding, not text translations or controller glyphs.
      try {
        var key=assembly.GetType("CSharpScript.Game.Module.UiNavigation.HotKeyComponent",true);
        var value=E.Parameter(typeof(object));
        buttonTag=E.Lambda<Func<object,string>>(E.Call(E.Convert(value,key),key.GetMethod("GetBindButtonTag",Members)),value).Compile();
        var navigation=assembly.GetType("UiNavigationViewManager",true);
        var field=navigation.GetField("_instance",BindingFlags.Static|BindingFlags.NonPublic);
        var owner=E.Variable(navigation);
        var get=navigation.GetMethod("GetCurrentViewHandle",Members);
        currentHandle=E.Lambda<Func<object>>(E.Block(new[]{owner},E.Assign(owner,E.Field(null,field)),
            E.Condition(E.Equal(owner,E.Constant(null,navigation)),E.Constant(null,typeof(object)),E.Convert(E.Call(owner,get),typeof(object))))).Compile();
        var method=get.ReturnType.GetMethod("GetActiveListenerByTag",Members);
        var tag=E.Parameter(typeof(string));
        listener=E.Lambda<Func<object,string,object>>(E.Convert(E.Call(E.Convert(value,get.ReturnType),method,tag),typeof(object)),value,tag).Compile();
        listenerRoot=RootReader(method.ReturnType);
      } catch {currentHandle=null;}
    }
    internal static int Read(IntPtr output,int capacity) {
      Array.Clear(buttons,0,buttons.Length);int count=0;
      if(views==null || pointer==null)return 0;
      for(int n=0;n<views.Length;++n)try {
        var view=views[n]==null?null:views[n]();if(view==null || items[n]==null)continue;
        for(int i=0;i<5;++i) {
          var root=items[n][i](view);if(root==null)continue;
          var address=pointer(root);if(address==IntPtr.Zero)continue;
          if(i<4)buttons[n*4+i]=address;
          // Keep the native auto-play button in its existing control. Only its
          // separate prompt and mode text belong to Other controller prompts.
          if(i==1)continue;
          if(count>=capacity)return -1;
          Marshal.WriteIntPtr(output,count*32,address);
          Marshal.WriteInt32(output,count*32+8,i==4?19:18+i);++count;
        }
      } catch {return -1;}
      // VideoView is separate from PlotView. Only expose the skip component,
      // never the video canvas, player or the skip action itself.
      if(video!=null)try {
        var view=video();
        var root=view==null?null:videoSkip(view);
        var address=root==null?IntPtr.Zero:pointer(root);
        if(address!=IntPtr.Zero) {
          if(count>=capacity)return -1;
          Marshal.WriteIntPtr(output,count*32,address);
          Marshal.WriteInt32(output,count*32+8,22);++count;
        }
      } catch {} // A retiring video must not invalidate unrelated story controls.
      return count;
    }
    internal static int PromptAction(object component) {
      if(currentHandle==null || pointer==null)return 11;
      try {
        var handle=currentHandle();var tag=buttonTag(component);
        if(handle==null || string.IsNullOrEmpty(tag))return 11;
        var target=listener(handle,tag);var root=target==null?null:listenerRoot(target);
        if(root==null)return 11;
        var address=pointer(root);
        for(int i=0;i<buttons.Length;++i)if(address!=IntPtr.Zero && buttons[i]==address)return 18+i%4;
      } catch {}
      return 11;
    }
  }
}
