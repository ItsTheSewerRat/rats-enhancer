// Execute the actual GLSL selection function with a small scalar vector shim.
#include <algorithm>
#include <cassert>
#include <cmath>
struct vec2 { float x, y; };
struct vec3 {
  float x, y, z;
  vec3(float x, float y, float z) : x(x), y(y), z(z) {}
  vec3(vec2 xy, float z) : x(xy.x), y(xy.y), z(z) {}
  vec3 operator+(vec3 b) const { return {x+b.x,y+b.y,z+b.z}; }
  vec3 operator-(vec3 b) const { return {x-b.x,y-b.y,z-b.z}; }
  vec3 operator*(float b) const { return {x*b,y*b,z*b}; }
};
vec3 operator*(float a, vec3 b) { return b*a; }
float dot(vec3 a, vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
float length(vec3 a) { return std::sqrt(dot(a,a)); }
vec3 normalize(vec3 a) { return a*(1.f/length(a)); }
float clamp(float a, float b, float c) { return std::clamp(a,b,c); }
using std::max;
using std::abs;
using std::sqrt;
// GLSL unsuffixed constants are floats; C++ needs mixed overloads.
float max(float a, double b) { return std::max(a,static_cast<float>(b)); }
float max(double a, float b) { return std::max(static_cast<float>(a),b); }
struct {
  struct { vec2 xy; } target{{0,0}};
  struct { float z; } view{10};
  struct { vec3 xyz; } ground{{0,.70710678f,-.70710678f}};
  struct { float x,y,z,w; } capsule{.45f,-.65f,.65f,.05f};
  struct { float x,y; } overhead{.2f,.4f};
} lens;
#define LENS_SELECTION_ONLY
#include "lens_obstruction.glsl"

int main() {
  const vec3 roof_normal=lens.ground.xyz;
  const vec3 wall_normal{1,0,0};
  // A ceiling directly in the character's line of sight qualifies.
  assert(LensSurfaceObstructs({0,0,8},roof_normal,false));
  // The same screen position on a vertical wall is preserved.
  assert(!LensSurfaceObstructs({0,0,8},wall_normal,false));
  // Hanging leaf cards qualify without a trunk, root or physics hit.
  assert(LensSurfaceObstructs({0,0,8},wall_normal,true));
  assert(!LensSurfaceObstructs({3,0,8},roof_normal,true));
  // The trigger is small, but a selected ceiling uses the independent visual
  // circle: eligible fragments outside the trigger must still be clearable.
  assert(LensSurfaceEligible({3,0,8},roof_normal,false));
  assert(!LensSurfaceEligible({0,0,8},wall_normal,false));
  assert(!LensSurfaceEligible({0,-3,8},roof_normal,false));
  assert(!LensSurfaceObstructs({0,0,12},roof_normal,true));
  assert(!LensSurfaceObstructs({0,-3,8},roof_normal,false));
  // Standing in a bush must not trigger clearance, despite body overlap.
  assert(!LensSurfaceObstructs({0,-.55f,9.4f},wall_normal,true));
  assert(!LensSurfaceObstructs({0,-2,9.4f},wall_normal,true));
  // Increasing the character radius admits a nearby leaf, independently of
  // screen-space circle size, while a remote prop remains untouched.
  assert(!LensSurfaceObstructs({.65f,0,8},wall_normal,true));
  lens.capsule.x=1.f;
  assert(LensSurfaceObstructs({.65f,0,8},wall_normal,true));
  assert(!LensSurfaceObstructs({3,0,8},wall_normal,true));
  lens.capsule.x=.45f;
  // Follow an off-centre character instead of the screen centre.
  lens.target.xy={3,0};
  assert(!LensSurfaceObstructs({0,0,8},roof_normal,true));
  assert(LensSurfaceObstructs({2.4f,0,8},roof_normal,true));
}
