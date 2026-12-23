// SPDX-License-Identifier: MIT
// WuWa settings surfaces. Leave interaction and focus to ImGui.
namespace settings {
using namespace rats::ui::skin;
constexpr ImVec4 white{.96f,.96f,.94f,1}, cool{.72f,.89f,.92f,1};
constexpr ImVec4 gold{1,.91f,.56f,1}, ink{.042f,.059f,.077f,1};
constexpr Skin palette{
    .rim = {.77f,.76f,.65f,.7f}, .accent = gold, .panel = ink, .panel_opacity = .94f};

inline ImU32 Color(ImVec4 color, float alpha = 1) {
    color.w *= alpha;
    return ImGui::GetColorU32(color);
}

// Use the native overlay font for scripts outside the private Latin atlas.
inline void Text(const char* label, ImVec2 origin, float room, ImU32 color,
                 float scale = 1.f, bool centered = false) {
    if (room <= 0) return;
    auto* list = ImGui::GetWindowDrawList();
    const Label face(label,scale>1,ImGui::GetFontSize()*scale);
    if (face.Fits(room)) {
        face.Draw(origin.x+(centered ? (room-face.width)*.5f : 0),origin.y,color);
        return;
    }
    const auto size = ImGui::CalcTextSize(label,nullptr,true);
    const auto x = origin.x+(centered ? std::max(0.f,(room-size.x)*.5f) : 0);
    list->PushClipRect({origin.x,origin.y-size.y},{origin.x+room,origin.y+size.y},true);
    list->AddText({x,origin.y-size.y*.5f},color,label,std::strstr(label,"##"));
    list->PopClipRect();
}

// Render only the visible page label. The hidden suffix remains part of ImGui's ID.
inline bool Title(const char* page,float x,float y,float width) {
    namespace art=wuwa::artwork;
    if (!current->signature) return false;
    const std::string_view label(page);
    const auto text=label.substr(0,label.find("##"));
    const auto& face=current->signature_face;
    const int units=art::TitleWidth(face,text);
    if (!units) return false;
    const float scale=std::min(width/float(units),ImGui::GetFontSize()*11.5f/256);
    const float half=art::cell*scale*.5f;
    float pen=x+(width-units*scale)*.5f;
    auto* list=ImGui::GetWindowDrawList();
    const ImTextureRef atlas(current->signature.texture);
    const auto ivory=Color({1.f,241.f/255,214.f/255,1.f});
    list->PushTexture(atlas);
    for (unsigned char c : text) {
        const int index=art::TitleGlyph(c);
        const int u=index%art::columns*art::cell, v=art::title_top+index/art::columns*art::cell;
        const float center=pen+face.advance[index]*.5f*scale;
        if (c!=' ') list->AddImage(atlas,{center-half,y-half},{center+half,y+half},
            {float(u)/art::width,float(v)/art::atlas_height},
            {float(u+art::cell)/art::width,float(v+art::cell)/art::atlas_height},ivory);
        pen+=(face.advance[index]+art::tracking)*scale;
    }
    list->PopTexture();
    return true;
}

// Keep the full width of the sunset while preserving headroom and the ground.
inline constexpr float rover_crop=.57f;
inline constexpr float CastAspect(const Sprite& art, int layout) {
    return layout==wuwa::artwork::rovers_header ? art.aspect/rover_crop : 3.65f;
}

inline void DrawCast(const Sprite& art, ImVec2 edge, ImVec2 q, int layout) {
    auto* d=ImGui::GetWindowDrawList();
    const float span=q.x-edge.x, h=q.y-edge.y;
    constexpr float portraits=.422f; // Stop just above the Rovers in the 4.0 illustration.
    const auto panel=[&](float x1,float x2,float skew1,float skew2,float u,float v,float crop) {
        const auto uv=[&](float x,float y) {
            return ImVec2{art.begin.x+(art.end.x-art.begin.x)*(u+(x-(x1+x2)*.5f)*crop/(art.aspect*h)),
                          art.begin.y+(art.end.y-art.begin.y)*(v+y*crop)};
        };
        d->AddImageQuad(ImTextureRef(art.texture),{x1+skew1,edge.y},{x2+skew2,edge.y},{x2-skew2,q.y},{x1-skew1,q.y},
            uv(x1+skew1,0),uv(x2+skew2,0),uv(x2-skew2,1),uv(x1-skew1,1),ImGui::GetColorU32(ImVec4(1,1,1,.98f)));
    };
    if (layout==wuwa::artwork::rovers_header) {
        panel(edge.x,q.x,0,0,.5f,.39f,rover_crop);
        return;
    }
    if (layout!=wuwa::artwork::split_header || span<h*3.f) {
        // Shift the focus toward both faces when only a narrow strip fits.
        panel(edge.x,q.x,0,0,std::clamp(.75f-.1f*span/h,.5f,.56f),0,portraits);
        return;
    }
    const float seam=edge.x+span*.425f, tilt=h*.075f;
    panel(edge.x,seam,0,tilt,.486f,.397f,.60f);
    panel(seam,q.x,tilt,0,.543f,0,portraits);
    d->AddLine({seam+tilt,edge.y},{seam-tilt,q.y},Color({.023f,.025f,.033f,1}),ImGui::GetFontSize()*.3f);
    d->AddLine({seam+tilt,edge.y},{seam-tilt,q.y},Color(gold,.84f),1.f);
}

template<int layout>
inline bool Header(const char* version, const char* page) {
    const auto p=ImGui::GetCursorScreenPos();
    const float w=ImGui::GetContentRegionAvail().x, em=ImGui::GetFontSize();
    if (w<13*em) return false;
    const auto& logo=current->wordmark;
    const auto& name=current->signature;
    const auto& art=current->panorama;
    const bool paired=logo && logo.aspect>0 && logo.aspect<3 && w>28*em;
    const float left=p.x+em*.8f;
    const float mark=paired ? std::min(6.1f*em*.89f*logo.aspect,w*.165f) : 0;
    const float start=paired ? left+mark+em*1.65f : left;
    const float length=std::min(w*(paired?.235f:.42f),em*(page?13.f:11.5f));
    const float room=p.x+w-start-length-em*.5f;
    const bool cast=art && art.aspect<2.f;
    const float aspect=cast ? CastAspect(art,layout) : art.aspect;
    const float h=std::clamp(art && aspect>0 ? room/aspect : w*.148f,4.1f*em,8.6f*em);
    if (!ImGui::IsRectVisible({w,h})) {
        ImGui::Dummy({w,h});
        return true;
    }
    const ImVec2 q{p.x+w,p.y+h};
    const float mid=p.y+h*.5f;
    auto* d=ImGui::GetWindowDrawList();
    constexpr ImVec4 background{.023f,.025f,.033f,1};
    const auto night=Color(background);
    d->AddRectFilled(p,q,night);
    const auto stamp=[&](const Sprite& art,float x,float y,float width) {
        const float half=width/(2*art.aspect);
        d->AddImage(ImTextureRef(art.texture),{x,y-half},{x+width,y+half},art.begin,art.end);
    };
    if (art && aspect>0) {
        const float span=std::min(room,h*aspect);
        const ImVec2 edge{q.x-span,p.y};
        if (cast) DrawCast(art,edge,q,layout);
        else Cover(art,edge,q,ImGui::GetColorU32(ImVec4(1,1,1,.98f)));
        const bool rovers=cast && layout==wuwa::artwork::rovers_header;
        const float fade=span*(rovers ? .085f : cast ? .16f : layout==wuwa::artwork::news_header ? .19f : .25f);
        // Ease both ends so the transition has no hard seam against the artwork.
        auto from=night;
        float x=edge.x;
        for (int i=1;i<=12;++i) {
            const float t=i/12.f;
            const float next=edge.x+fade*t;
            const auto to=Color(background,1-t*t*(3-2*t));
            d->AddRectFilledMultiColor({x,p.y},{next,q.y},from,to,to,from);
            x=next;
            from=to;
        }
        if (!rovers) d->AddRectFilledMultiColor(p,q,0,0,Color(ink,.15f),Color(ink,.15f));
    }
    if (paired) {
        stamp(logo,left,mid,mark);
        const float x=start-em*.83f;
        d->AddLine({x,mid-h*.29f},{x,mid+h*.29f},Color(gold,.46f));
        d->AddQuadFilled({x-2,mid},{x,mid-4},{x+2,mid},{x,mid+4},Color(gold));
    } else if (logo && logo.aspect>=3) {
        stamp(logo,start,p.y+h*.20f,length);
    } else {
        Text("WUTHERING WAVES",{start,p.y+h*.20f},length,Color(gold),.84f,true);
    }
    const bool number=version && *version && w>=18*em;
    const float title_h=std::min(h,8.6f*em);
    const float center=paired ? mid-(number ? title_h*.09f : 0) : p.y+h*(number?.51f:.64f);
    if (!page && name && name.aspect>0) stamp(name,start,center,length);
    else if (!page || !Title(page,start,center,length))
        Text(page?page:"ENHANCER",{start,center},length,Color(white),1.18f,true);
    if (number) {
        const float y=paired ? mid+title_h*.21f : p.y+h*.83f;
        const Label value(version,false,em*.82f);
        const float line=(length-(value.width?value.width:ImGui::CalcTextSize(version).x))*.5f-em*.65f;
        if (line>0) {
            d->AddLine({start,y},{start+line,y},Color(gold,.52f));
            d->AddLine({start+length-line,y},{start+length,y},Color(gold,.52f));
        }
        Text(version,{start,y},length,Color(white,.84f),.82f,true);
    }
    d->AddLine({p.x,q.y-1},{q.x,q.y-1},Color(gold,.32f));
    ImGui::Dummy({w,h});
    return true;
}

inline bool Surface(Slot slot, ImVec2 p, ImVec2 q) {
    auto* d = ImGui::GetWindowDrawList();
    if (slot==Wallpaper) {
        const auto opacity=current->panel_opacity;
        const auto top=Color({.033f,.035f,.04f,opacity});
        const auto bottom=Color({.061f,.063f,.07f,opacity});
        d->AddRectFilledMultiColor(p,q,top,top,Color({.11f,.102f,.086f,opacity}),bottom);
        // Keep the dial anchored to the pane, independent of scrolling and header crops.
        const float r=std::min({(q.x-p.x)*.42f,(q.y-p.y)*.45f,ImGui::GetFontSize()*20.f});
        if (r<100.f) return true;
        const ImVec2 origin{q.x+r*.09f,q.y+r*.09f};
        static const auto arc=[] {
            std::array<ImVec2,61> unit{};
            for (size_t i=0;i<unit.size();++i) {
                const float angle=float(i)*1.57079633f/(unit.size()-1);
                unit[i]={-std::cos(angle),-std::sin(angle)};
            }
            return unit;
        }();
        const auto point=[&](size_t i,float radius) {
            return ImVec2(origin.x+radius*arc[i].x,origin.y+radius*arc[i].y);
        };
        std::array<ImVec2,arc.size()> line;
        for (const float radius : {r*.62f,r*.87f,r,r*1.03f}) {
            for (size_t i=0;i<arc.size();++i) line[i]=point(i,radius);
            d->AddPolyline(line.data(),int(line.size()),Color(gold,radius==r?.105f:.05f),0,1.f);
        }
        for (int i=0;i<=60;++i) {
            const bool major=i%6==0;
            d->AddLine(point(i,r*.985f),point(i,r*(major?.917f:.963f)),Color(gold,major?.18f:.10f),1.f);
        }
        for (int i : {12,30,48}) {
            const auto v=point(i,r*.87f);
            const float a=r*.022f;
            d->AddQuadFilled({v.x-a*.52f,v.y},{v.x,v.y-a},{v.x+a*.52f,v.y},{v.x,v.y+a},Color(gold,.28f));
        }
        return true;
    }
    if (slot==Row || slot==HoverRow) {
        const bool hover = slot==HoverRow;
        const auto left = Color({.09f,.096f,.11f,1},.96f);
        const auto right = Color({.014f,.018f,.024f,1},.9f);
        d->AddRectFilledMultiColor(p,q,left,right,right,left);
        if (hover) d->AddRectFilled(p,q,Color(white,.065f));
        d->AddRect(p,q,Color(hover ? gold : white,hover ? .74f : .17f));
        if (q.x-p.x>8 && q.y-p.y>8)
            d->AddRect({p.x+2,p.y+2},{q.x-2,q.y-2},Color(white,hover ? .10f : .045f));
        return true;
    }
    if (slot==Section) {
        const auto a = Color({.17f,.16f,.14f,1},.86f);
        d->AddRectFilledMultiColor(p,q,a,0,0,a);
        const float x=p.x+(q.y-p.y)*.32f, y=(q.y+p.y)*.5f, r=(q.y-p.y)*.21f;
        for (int i=0;i<3;++i)
            d->AddLine({x-r*.5f+i*r*.66f,y+r},{x+r*.5f+i*r*.66f,y-r},
                       Color(gold,1.f-i*.28f),r*.37f);
        return true;
    }
    if (slot==Action || slot==HoverAction) {
        d->AddRectFilled(p,q,Color({.10f,.13f,.15f,1},.88f),3);
        d->AddRect(p,q,Color(white,.28f),3);
        return true;
    }
    return false;
}

inline bool SectionTitle(const char* label,float width,bool collapsible) {
    const float w=width>0 ? width : ImGui::GetContentRegionAvail().x;
    const float h=ImGui::GetFrameHeight();
    const auto p=ImGui::GetCursorScreenPos();
    bool open=false;
    if (collapsible) {
        for (auto col : {ImGuiCol_Text,ImGuiCol_Header,ImGuiCol_HeaderHovered,ImGuiCol_HeaderActive})
            ImGui::PushStyleColor(col,0u);
        open=ImGui::CollapsingHeader(label);
        ImGui::PopStyleColor(4);
    } else ImGui::Dummy({w,h});
    if (ImGui::IsItemVisible()) {
        BackgroundAt(Section,p,{w,h});
        const float y=p.y+h*.5f;
        if (collapsible) {
            auto* d=ImGui::GetWindowDrawList();
            const auto ink=Color(gold,ImGui::IsItemHovered()?1.f:.74f);
            const float x=p.x+w-h*.55f, r=h*.14f, dir=open?-1.f:1.f;
            if (ImGui::IsItemHovered()) d->AddRectFilled(p,{p.x+w,p.y+h},Color(white,.08f));
            for (float dx : {-r,r})
                d->AddLine({x+dx,y-dir*r*.5f},{x,y+dir*r*.5f},ink,1.8f);
        }
        Text(label,{p.x+h,y},w-h*(collapsible?2.f:1.f),Color(white),1.04f);
    }
    return open;
}

inline bool Filter(const char* id,const char* hint,char* buffer,size_t capacity) {
    const auto p=ImGui::GetCursorScreenPos();
    const float w=ImGui::CalcItemWidth(), h=ImGui::GetFrameHeight();
    if (w<h*3) {
        return ImGui::InputTextWithHint(id,hint,buffer,capacity);
    }
    auto* d=ImGui::GetWindowDrawList();
    const float y=p.y+h*.5f, x=p.x+h*.48f, edge=p.x+w;
    const ImVec2 q{edge,p.y+h};
    const bool visible=ImGui::IsRectVisible({w,h});
    if (visible) d->AddRectFilled(p,q,Color({.033f,.034f,.037f,1},.9f),h*.18f);
    ImGui::BeginGroup();
    ImGui::SetCursorScreenPos({p.x+h,p.y});
    ImGui::SetNextItemWidth(w-h*2);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0.f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg,0u);
    bool changed=ImGui::InputText(id,buffer,capacity);
    const bool active=ImGui::IsItemActive();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    const auto icon=Color(active ? gold : white,.81f);
    if (visible) {
        const auto line=Color(active ? gold : white,active ? .9f : ImGui::IsMouseHoveringRect(p,q) ? .52f : .22f);
        d->AddRect(p,q,line,h*.18f);
        d->AddCircle({x,y-h*.04f},h*.18f,icon,18,1.6f);
        d->AddLine({x+h*.13f,y+h*.09f},{x+h*.27f,y+h*.23f},icon,1.8f);
        if (!*buffer && !active) Text(hint,{p.x+h+4,y},w-2*h,Color(white,.61f),.95f);
    }
    ImGui::SameLine(0,0);
    if (*buffer) {
        ImGui::PushID(id);
        if (ImGui::InvisibleButton("##clear",{h,h})) {buffer[0]=0;changed=true;}
        const float r=h*.14f, cx=edge-h*.5f;
        if (ImGui::IsItemVisible()) for (float v : {-r,r}) d->AddLine({cx-r,y-v},{cx+r,y+v},ImGui::IsItemHovered()?Color(gold):icon,1.6f);
        ImGui::SetItemTooltip("%s",i18n::Tr("Clear search"));
        ImGui::PopID();
    } else ImGui::Dummy({h,h});
    ImGui::EndGroup();
    return changed;
}

inline bool Choice(const char* label,bool selected,const char* detail) {
    const auto p=ImGui::GetCursorScreenPos();
    const float w=ImGui::GetContentRegionAvail().x, h=ImGui::GetFrameHeight();
    const auto size=ImGui::CalcTextSize(label,nullptr,true);
    const Label face(label,false,ImGui::GetFontSize());
    const float textWidth=face.width ? face.width : size.x;
    const Label rule(detail?detail:"",false,ImGui::GetFontSize()*.92f);
    const float status=detail ? (rule.width ? rule.width : ImGui::CalcTextSize(detail).x) : 0;
    const bool stack=detail && w<textWidth+status+h*1.6f;
    const float height=stack ? h*1.65f : h;
    for (auto col : {ImGuiCol_Header,ImGuiCol_HeaderHovered,ImGuiCol_HeaderActive,ImGuiCol_Text})
        ImGui::PushStyleColor(col,0u);
    const bool changed=ImGui::Selectable(label,selected,0,{w,height});
    ImGui::PopStyleColor(4);
    if (!ImGui::IsItemVisible()) return changed;
    auto* d=ImGui::GetWindowDrawList();
    const ImVec2 end{p.x+w,p.y+height};
    const bool hot=ImGui::IsItemHovered();
    d->AddRectFilled(p,end,Color({.035f,.036f,.039f,1},.85f),2.f);
    if (selected || hot) {
        d->AddRectFilled(p,end,Color(selected?gold:white,hot?.16f:.1f),2.f);
        d->AddRectFilled(p,{p.x+2,end.y},Color(selected?gold:white));
    }
    const float inset=h*.42f;
    const float reserve=detail ? (stack?0:status+inset) : (selected?h*.5f:0);
    Text(label,{p.x+inset,p.y+h*.5f},w-2*inset-reserve,Color(selected?gold:white));
    if (detail) {
        const float x=stack ? p.x+inset : end.x-inset-status;
        Text(detail,{x,stack?p.y+h*1.18f:p.y+h*.5f},end.x-x,Color(white,.77f),.92f);
    } else if (selected) {
        const float x=end.x-inset,y=p.y+h*.5f;
        d->AddCircle({x,y},h*.19f,Color(gold),18,1.4f);
        d->AddCircleFilled({x,y},h*.095f,Color(gold));
    }
    return changed;
}


inline void ArrowKey(float x,float y,float r,float dir,bool available) {
    auto* d=ImGui::GetWindowDrawList();
    d->AddCircleFilled({x,y},r,Color(white,available ? .94f : .29f),20);
    const float t=std::max(1.3f,r*.24f);
    for (float dy : {-1.f,1.f})
        d->AddLine({x-dir*r*.16f,y+dy*r*.43f},{x+dir*r*.23f,y},Color(ink),t);
}

inline void Toggle(ImVec2 p,float width,float height,float label,bool on) {
    const float em=ImGui::GetFontSize(), y=p.y+height*.5f;
    const float right=p.x+width-.66f*em, r=height*.30f;
    const float w=std::min(width*.40f,width-label-2.f*em);
    auto* d=ImGui::GetWindowDrawList();
    if (w < 5.2f*em) {
        d->AddCircle({right-r,y},r*.82f,Color(on ? gold : white),20,1.4f);
        if (on) d->AddCircleFilled({right-r,y},r*.52f,Color(gold));
        return;
    }
    d->AddRectFilled({right-w,y-r},{right,y+r},Color(white,.083f),r);
    ArrowKey(right-w+r,y,r,-1,on);
    ArrowKey(right-r,y,r,1,!on);
    Text(i18n::Tr(on ? "On" : "Off"),{right-w+r*2,y},w-4*r,Color(on ? cool : white),1,true);
}

inline bool Slider(const char* label,ImGuiDataType type,void* value,const void* low,
                   const void* high,const char* format,ImGuiSliderFlags flags) {
    // Limit custom display formatting to the numeric formats used on this page.
    // Always use the original ImGui control for typed input, clamping and focus.
    const std::string_view fmt=format ? format : "";
    const bool real=type==ImGuiDataType_Float || type==ImGuiDataType_Double;
    const bool supported=(real && (fmt=="%.0f" || fmt=="%.1f" || fmt=="%.0f%%" || fmt=="%.9g")) ||
                         (type==ImGuiDataType_S32 && (fmt=="%d%%" || fmt=="%d FPS" || fmt=="%d")) ||
                         ((real || type==ImGuiDataType_S32) && !fmt.empty() && fmt.find('%')==fmt.npos);
    const float em=ImGui::GetFontSize(), w=ImGui::CalcItemWidth(), h=ImGui::GetFrameHeight();
    const auto compact=[&] {
        ImGui::PushStyleColor(ImGuiCol_SliderGrab,Color(gold,.60f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive,Color(gold));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,Color(white,.08f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive,Color(white,.14f));
        const bool changed=ImGui::SliderScalar(label,type,value,low,high,format,flags);
        ImGui::PopStyleColor(4);
        return changed;
    };
    if (!supported || (flags & ImGuiSliderFlags_Logarithmic) || label[0]!='#' || w<7*em)
        return compact();
    const auto number=[type](const void* input)->double {
        if (type==ImGuiDataType_S32) return *static_cast<const int*>(input);
        if (type==ImGuiDataType_Float) return *static_cast<const float*>(input);
        return *static_cast<const double*>(input);
    };
    float room=em*(type==ImGuiDataType_Double ? 6.4f : type==ImGuiDataType_S32 ? 5.5f : 3.9f);
    if (fmt.find('%')==fmt.npos) {
        const Label literal(format,false,em);
        room=std::max(room,(literal.width ? literal.width : ImGui::CalcTextSize(format).x)+.85f*em);
    }
    const float width=w-room;
    if (width<3.6f*em) return compact();
    ImGui::BeginGroup();
    const auto p=ImGui::GetCursorScreenPos();
    const float cy=p.y+h*.5f;
    const double a=number(low), b=number(high);
    const float t=b==a ? 0.f : float(std::clamp((number(value)-a)/(b-a),0.,1.));
    const float radius=em*.24f, start=p.x+2+radius, end=p.x+width-2-radius;
    auto* d=ImGui::GetWindowDrawList();
    static thread_local ImGuiID active=0;
    const auto id=ImGui::GetID(label);
    const bool input=active==id && ImGui::GetIO().WantTextInput;
    const bool discrete=type==ImGuiDataType_S32 && b-a==3 && (flags & ImGuiSliderFlags_NoInput);
    if (ImGui::IsRectVisible({width,h}) && discrete) {
        const float step=(width-4)*.25f;
        for (int i=0;i<4;i++) {
            const float x=p.x+2+i*step;
            const bool selected=i==int(number(value)-a);
            d->AddRectFilled({x+1,cy-em*.23f},{x+step-1,cy+em*.23f},Color(selected?gold:white,selected?.96f:.2f),em*.1f);
        }
    } else if (ImGui::IsRectVisible({width,h})) {
        d->AddLine({start,cy},{end,cy},Color(white,.18f),em*.22f);
        if (t>0) d->AddLine({start,cy},{start+(end-start)*t,cy},Color(gold,.9f),em*.22f);
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding,radius);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize,radius*2);
    ImGui::PushStyleColor(ImGuiCol_FrameBg,0u);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,Color(white,.06f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive,Color(ink,input ? 1.f : .1f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab,discrete ? 0u : Color(white));
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive,discrete ? 0u : Color(gold));
    ImGui::PushStyleColor(ImGuiCol_Text,input ? Color(white) : 0u);
    ImGui::SetNextItemWidth(width);
    const bool changed=ImGui::SliderScalar(label,type,value,low,high,format,flags);
    if (ImGui::IsItemActive()) active=id;
    else if (active==id) active=0;
    ImGui::PopStyleColor(6);
    ImGui::PopStyleVar(3);
    ImGui::SameLine(0,0);
    ImGui::Dummy({room,h});
    if (ImGui::IsItemVisible()) {
        char buffer[64];
        if (fmt.find('%')==fmt.npos) std::snprintf(buffer,sizeof(buffer),"%s",format);
        else if (real) std::snprintf(buffer,sizeof(buffer),format,number(value));
        else std::snprintf(buffer,sizeof(buffer),format,*static_cast<int*>(value));
        Text(buffer,{p.x+width,cy},room,Color(cool),1,true);
    }
    ImGui::EndGroup();
    return changed;
}

inline void ComboField(ImVec2 p,float w,float h,bool hover) {
    const float y=p.y+h*.5f, r=h*.37f;
    auto* d=ImGui::GetWindowDrawList();
    const ImVec2 a{p.x,y-r}, b{p.x+w-2,y+r};
    d->AddRectFilled(a,b,Color(white,hover?.145f:.075f),r);
    d->AddRect(a,b,Color(hover?gold:white,hover?.6f:.13f),r);
    DropdownArrow(p.x+w-h*.58f,y,h*.19f);
}

template<int layout>
inline constexpr Decoration decoration{Header<layout>,Surface,SectionTitle,Filter,Choice,Toggle,Slider,ComboField};

// Keep categories fixed while scrolling. In a short dock the same icons
// run across the top so every page remains reachable.
template<size_t N, size_t P>
bool Pages(int& page,char (&search)[N],const rats::ui::Page (&pages)[P]) {
    const auto p=ImGui::GetCursorScreenPos();
    const auto size=ImGui::GetContentRegionAvail();
    const float em=ImGui::GetFontSize();
    const bool vertical=size.x>=em*22 && size.y>=em*2.15f*P;
    const float pitch=vertical ? std::min(size.y/P,em*3.35f) : std::max(1.f,size.x/P);
    const float side=vertical ? em*3.25f : em*2.3f;
    const auto previous=page;
    auto* d=ImGui::GetWindowDrawList();
    const float edge=p.x+side-2;
    if (vertical && ImGui::IsRectVisible({side,size.y})) {
        d->AddLine({edge,p.y},{edge,p.y+size.y},Color(white,.13f));
        for (size_t i=0;i<P;++i) {
            const float top=p.y+i*pitch;
            if (!ImGui::IsRectVisible({p.x,top},{edge,top+pitch})) continue;
            for (float j : {.14f,.5f,.86f})
                d->AddCircleFilled({edge-em*.21f,top+pitch*j},em*.05f,Color(white,.23f),6);
        }
    }
    for (size_t i=0;i<P;++i) {
        const auto& tab=pages[i];
        const ImVec2 a{p.x+(vertical?0:pitch*i),p.y+(vertical?pitch*i:0)};
        const ImVec2 b{a.x+(vertical?side:pitch),a.y+(vertical?pitch:side)};
        ImGui::SetCursorScreenPos(a);
        for (auto col : {ImGuiCol_Button,ImGuiCol_ButtonActive,ImGuiCol_ButtonHovered,ImGuiCol_Text,ImGuiCol_Border})
            ImGui::PushStyleColor(col,0u);
        if (ImGui::Button(tab.label,{b.x-a.x,b.y-a.y})) {
            page=int(i);
            search[0]=0;
        }
        ImGui::PopStyleColor(5);
        if (!ImGui::IsItemVisible()) continue;
        const bool hot=ImGui::IsItemHovered();
        if (hot) ImGui::SetTooltip("%.*s",int(std::strcspn(tab.label,"#")),tab.label);
        const bool selected=!search[0] && int(i)==page;
        if (selected || hot) {
            const auto tint=Color(selected ? gold : white,selected?.135f:.085f);
            d->AddRectFilledMultiColor(a,b,0,tint,tint,0);
            if (selected) {
                const auto from=vertical ? ImVec2(edge,a.y+2) : ImVec2(a.x+2,b.y-2);
                const auto to=vertical ? ImVec2(edge,b.y-2) : ImVec2(b.x-2,b.y-2);
                d->AddLine(from,to,Color(gold,.22f),6);
                d->AddLine(from,to,Color(gold),2);
            }
        }
        const float radius=std::min({pitch*.27f,side*.26f,em*.68f});
        TabIcon(tab.icon,(a.x+b.x)*.5f,(a.y+b.y)*.5f,radius,selected||hot?1.f:.74f,selected?&gold:&white);
    }
    if (vertical) {
        ImGui::SetCursorScreenPos({p.x+side+em*.45f,p.y});
    } else ImGui::SetCursorScreenPos({p.x,p.y+side+ImGui::GetStyle().ItemSpacing.y});

    const bool child=vertical || (size.y>em*10 && size.x>em*14);
    const float width=ImGui::GetContentRegionAvail().x, h=ImGui::GetFrameHeight();
    const auto where=ImGui::GetCursorScreenPos();
    const char* title=pages[page].label;
    float titleWidth=6*em;
    for (const auto& tab : pages) {
        const Label face(tab.label,true,em*1.1f);
        titleWidth=std::max(titleWidth,(face.width ? face.width : ImGui::CalcTextSize(tab.label,nullptr,true).x)+em*2.5f);
    }
    if (width>titleWidth+em*10) {
        if (ImGui::IsRectVisible({titleWidth,h})) {
            const auto y=where.y+h*.5f;
            TabIcon(pages[page].icon,where.x+em*.66f,y,em*.45f,1,&gold);
            Text(title,{where.x+em*1.65f,y},titleWidth-1.65f*em,Color(white),1.10f);
        }
        ImGui::SetCursorPosX(ImGui::GetCursorPosX()+titleWidth);
    }
    ImGui::SetNextItemWidth(-1.f);
    const bool changed=Filter("##search",i18n::Tr("Search all settings..."),search,N);
    if (child) {
        ImGui::SetCursorScreenPos({where.x,ImGui::GetCursorScreenPos().y});
        ImGui::BeginChild("##settings",{0,0});
    }
    if (changed || previous!=page) ImGui::SetScrollY(0);
    return child;
}
} // namespace settings
