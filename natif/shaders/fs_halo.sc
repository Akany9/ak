$input v_texcoord0
// Halo des lumières (bloom) : ce qui dépasse le blanc de l'écran, réduit de moitié en moitié puis remonté (filtre « dual Kawase »).
#include <bgfx_shader.sh>
SAMPLER2D(s_scene, 0);
uniform vec4 u_halo;   // passe (0 : seuil et réduction, 1 : réduction, 2 : agrandissement), texel de la source x y, seuil
vec3 lit(vec2 uv, vec2 o) { vec3 c = min(texture2DLod(s_scene, uv + o * u_halo.yz, 0.0).xyz, vec3_splat(4.0)); if (u_halo.x < 0.5) { float m = max(c.x, max(c.y, c.z)); c *= max(m - u_halo.w, 0.0) / max(m, 1e-3); } return c; }
void main() {
  vec3 c; if (u_halo.x < 1.5) c = (lit(v_texcoord0, vec2_splat(0.0)) * 4.0 + lit(v_texcoord0, vec2(1.0, 1.0)) + lit(v_texcoord0, vec2(-1.0, 1.0)) + lit(v_texcoord0, vec2(1.0, -1.0)) + lit(v_texcoord0, vec2(-1.0, -1.0))) / 8.0;
  else c = (lit(v_texcoord0, vec2(-1.0, 0.0)) + lit(v_texcoord0, vec2(1.0, 0.0)) + lit(v_texcoord0, vec2(0.0, -1.0)) + lit(v_texcoord0, vec2(0.0, 1.0)) + (lit(v_texcoord0, vec2(0.5, 0.5)) + lit(v_texcoord0, vec2(-0.5, 0.5)) + lit(v_texcoord0, vec2(0.5, -0.5)) + lit(v_texcoord0, vec2(-0.5, -0.5))) * 2.0) / 12.0 * 0.85;
  gl_FragColor = vec4(c, 1.0);
}
