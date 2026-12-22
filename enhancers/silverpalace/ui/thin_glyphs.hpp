// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace silverpalace::font_files {
struct ThinGlyphs {
    std::vector<uint8_t> glyf, loca;
    uint16_t max_points = 0, max_contours = 0;
};

namespace thin {
struct Outline final : IDWriteGeometrySink {
    using Point = D2D1_POINT_2F;
    struct Vertex { Point p; bool on; };
    std::vector<Vertex> vertices;
    std::vector<uint16_t> ends;
    bool valid = true, open = false, prefetch = false;

    // GetGlyphRunOutline consumes the sink synchronously.
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id != __uuidof(IUnknown) && id != __uuidof(IDWriteGeometrySink)) return E_NOINTERFACE;
        *out = static_cast<IDWriteGeometrySink*>(this);
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() noexcept override { return 1; }
    ULONG STDMETHODCALLTYPE Release() noexcept override { return 1; }
    void STDMETHODCALLTYPE SetFillMode(D2D1_FILL_MODE) noexcept override {}
    void STDMETHODCALLTYPE SetSegmentFlags(D2D1_PATH_SEGMENT) noexcept override {}
    HRESULT STDMETHODCALLTYPE Close() noexcept override { return valid && !open ? S_OK : E_FAIL; }

    void Add(Point p, bool on) {
        if (!open || vertices.size() >= UINT16_MAX || !std::isfinite(p.x) || !std::isfinite(p.y)) valid = false;
        else vertices.push_back({p, on});
    }
    void STDMETHODCALLTYPE BeginFigure(Point p, D2D1_FIGURE_BEGIN kind) noexcept override {
        if (prefetch) return;
        if (open || kind != D2D1_FIGURE_BEGIN_FILLED) valid = false;
        open = true;
        Add(p, true);
    }
    void STDMETHODCALLTYPE AddLines(const Point* p, UINT32 count) noexcept override {
        if (prefetch) return;
        for (UINT32 i = 0; i < count && valid; ++i) Add(p[i], true);
    }
    static Point Mid(Point a, Point b) { return {(a.x+b.x)*.5f, (a.y+b.y)*.5f}; }

    // TrueType curves degree-elevated by DirectWrite reduce exactly. Subdivide
    // other cubics until the midpoint-matched quadratic is within half a unit.
    void Curve(Point a, Point b, Point c, Point d, int depth = 0) {
        if (!valid) return;
        const float dx = d.x-a.x+3*(b.x-c.x), dy = d.y-a.y+3*(b.y-c.y);
        if (dx*dx + dy*dy <= 100) {
            Add({(3*(b.x+c.x)-a.x-d.x)*.25f, (3*(b.y+c.y)-a.y-d.y)*.25f}, false);
            Add(d, true);
        } else if (depth < 8) {
            const auto ab = Mid(a,b), bc = Mid(b,c), cd = Mid(c,d);
            const auto l = Mid(ab,bc), r = Mid(bc,cd), m = Mid(l,r);
            Curve(a,ab,l,m,depth+1);
            Curve(m,r,cd,d,depth+1);
        } else valid = false;
    }
    void STDMETHODCALLTYPE AddBeziers(const D2D1_BEZIER_SEGMENT* curves, UINT32 count) noexcept override {
        if (prefetch) return;
        if (!open || vertices.empty()) valid = false;
        for (UINT32 i = 0; i < count && valid; ++i)
            Curve(vertices.back().p, curves[i].point1, curves[i].point2, curves[i].point3);
    }
    void STDMETHODCALLTYPE EndFigure(D2D1_FIGURE_END kind) noexcept override {
        if (prefetch) return;
        if (!open || kind != D2D1_FIGURE_END_CLOSED || !valid) { valid = false; return; }
        open = false;
        const size_t start = ends.empty() ? 0 : ends.back()+1;
        const auto a = vertices[start].p, b = vertices.back().p;
        if (a.x == b.x && a.y == b.y) vertices.pop_back();
        if (vertices.size() < start+3) vertices.resize(start);
        else ends.push_back(static_cast<uint16_t>(vertices.size()-1));
    }

    struct Edge { float x, y, length, limit; };
    std::vector<Edge> edges;
    bool Encode(float amount, float reduction, ThinGlyphs* output) {
        if (FAILED(Close())) return false;
        if (ends.empty()) return true; // Space and other empty glyphs.
        edges.resize(vertices.size());
        double area = 0, dominant = 0, perimeter = 0;
        size_t first = 0;
        for (const auto last : ends) {
            double contour = 0;
            for (size_t i = first; i <= last; ++i) {
                const Point a = vertices[i].p, b = vertices[i == last ? first : i+1].p;
                const float x = b.x-a.x, y = b.y-a.y, len = std::sqrt(x*x+y*y);
                edges[i] = len > 0 ? Edge{x/len,y/len,len,amount} : Edge{};
                contour += double(a.x)*b.y-double(b.x)*a.y;
                perimeter += len;
            }
            if (std::abs(contour) > std::abs(dominant)) dominant = contour;
            area += contour;
            first = last+1;
        }
        // Opposite edges of a thin stem must not meet. Limit the inset by
        // ink area/perimeter and the local thickness at each edge midpoint.
        if (perimeter > 0) amount = std::min(amount, float(.24*std::abs(area)/perimeter));
        const float sign = dominant < 0 ? -1.f : 1.f;
        if (edges.size() <= 192) {
            for (size_t i = 0; i < edges.size(); ++i) {
                auto& e = edges[i];
                const Point p{vertices[i].p.x + .5f*e.length*e.x, vertices[i].p.y + .5f*e.length*e.y};
                for (size_t j = 0; j < edges.size(); ++j) {
                    const auto& f = edges[j];
                    const float dot = e.x*f.x + e.y*f.y;
                    if (dot >= -.5f) continue;
                    const float x = p.x-vertices[j].p.x, y = p.y-vertices[j].p.y;
                    const float along = x*e.x+y*e.y;
                    if (along > 0 || along < f.length*dot) continue;
                    const float across = sign*(x*f.y-y*f.x)/dot;
                    if (across > 0) e.limit = std::min(e.limit, .30f*across);
                }
            }
        }
        int loX = INT16_MAX, loY = INT16_MAX, hiX = INT16_MIN, hiY = INT16_MIN;
        first = 0;
        for (const auto last : ends) {
            for (size_t i = first; i <= last; ++i) {
                auto& p = vertices[i].p;
                const auto& a = edges[i == first ? last : i-1];
                const auto& b = edges[i];
                const float scale = sign * reduction * std::min({amount,a.limit,b.limit}) /
                    std::max(.5f, 1+a.x*b.x+a.y*b.y);
                const float x = std::round(p.x-scale*(a.y+b.y)), y = std::round(-p.y-scale*(a.x+b.x));
                if (!(x >= INT16_MIN && x <= INT16_MAX && y >= INT16_MIN && y <= INT16_MAX)) return false;
                p = {x,y};
                loX = std::min(loX,int(x)); hiX = std::max(hiX,int(x));
                loY = std::min(loY,int(y)); hiY = std::max(hiY,int(y));
            }
            // TrueType expects clockwise exteriors in y-up coordinates.
            if (dominant < 0) std::reverse(vertices.begin()+first+1, vertices.begin()+last+1);
            first = last+1;
        }

        auto& bytes = output->glyf;
        const auto word = [&](int v) { bytes.push_back(uint8_t(v >> 8)); bytes.push_back(uint8_t(v)); };
        word(int(ends.size())); word(loX); word(loY); word(hiX); word(hiY);
        for (auto last : ends) word(last);
        word(0); // Expanded outlines cannot reuse the original hint program.
        const size_t flags = bytes.size();
        for (const auto& v : vertices) bytes.push_back(v.on ? 1 : 0);
        for (int axis = 0; axis < 2; ++axis) {
            int prev = 0;
            for (size_t i = 0; i < vertices.size(); ++i) {
                const int next = int(axis ? vertices[i].p.y : vertices[i].p.x);
                const int delta = next-prev;
                if (delta < INT16_MIN || delta > INT16_MAX) return false;
                if (std::abs(delta) <= 255) {
                    if (delta >= 0) bytes[flags+i] |= uint8_t(16 << axis);
                    if (delta) {
                        bytes[flags+i] |= uint8_t(2 << axis);
                        bytes.push_back(uint8_t(std::abs(delta)));
                    }
                } else word(delta);
                prev = next;
            }
        }
        while (bytes.size() % 4) bytes.push_back(0);
        output->max_points = std::max(output->max_points, uint16_t(vertices.size()));
        output->max_contours = std::max(output->max_contours, uint16_t(ends.size()));
        vertices.clear();
        ends.clear();
        return true;
    }
};
} // namespace thin

inline bool ThinOutlines(IDWriteFontFace* face, int reduction, ThinGlyphs* result) {
    if (!face || !result || reduction < 1 || reduction > 100) return false;
    const auto type = face->GetType();
    if (type != DWRITE_FONT_FACE_TYPE_TRUETYPE && type != DWRITE_FONT_FACE_TYPE_CFF) return false;
    DWRITE_FONT_METRICS metrics{};
    face->GetMetrics(&metrics);
    const auto count = face->GetGlyphCount();
    if (!count || !metrics.designUnitsPerEm) return false;
    ThinGlyphs data;
    thin::Outline sink;
    // Reserve outside DirectWrite's noexcept callbacks.
    sink.vertices.reserve(UINT16_MAX);
    sink.ends.reserve(UINT16_MAX/3);
    const float em = metrics.designUnitsPerEm;
    for (uint32_t i = 0; i <= count; ++i) {
        if (data.glyf.size() > 256u*1024*1024) return false;
        for (int shift : {24,16,8,0}) data.loca.push_back(uint8_t(data.glyf.size() >> shift));
        if (i == count) break;
        // Warm the DirectWrite outline cache in short runs. Read back each
        // glyph at the origin to preserve exact bearings and empty slots.
        if (i % 64 == 0) {
            uint16_t ids[64];
            const auto n = std::min(64u, count-i);
            for (uint32_t j = 0; j < n; ++j) ids[j] = uint16_t(i+j);
            sink.prefetch = true;
            face->GetGlyphRunOutline(em,ids,nullptr,nullptr,n,FALSE,FALSE,&sink);
            sink.prefetch = false;
        }
        const auto glyph = static_cast<uint16_t>(i);
        if (FAILED(face->GetGlyphRunOutline(em,&glyph,nullptr,nullptr,1,FALSE,FALSE,&sink)) ||
            !sink.Encode(em*.026f,reduction*.01f,&data)) return false;
    }
    if (data.glyf.empty()) return false;
    *result = std::move(data);
    return true;
}
} // namespace silverpalace::font_files
