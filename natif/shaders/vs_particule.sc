$input a_position, i_data0, i_data1, i_data2, i_data3
$output v_monde, v_uv, v_color0, v_perso
// Particules face à l'œil : i_data0 centre et demi-taille ; 1 couleur ; 2 sorte, âge (0 à 1), graine, angle ; 3 étirement (m).
#include <bgfx_shader.sh>
uniform vec4 u_oeil;
void main() {
  vec3 dx, dy; dx.x = mul(u_view, vec4(1.0, 0.0, 0.0, 0.0)).x; dx.y = mul(u_view, vec4(0.0, 1.0, 0.0, 0.0)).x; dx.z = mul(u_view, vec4(0.0, 0.0, 1.0, 0.0)).x;
  dy.x = mul(u_view, vec4(1.0, 0.0, 0.0, 0.0)).y; dy.y = mul(u_view, vec4(0.0, 1.0, 0.0, 0.0)).y; dy.z = mul(u_view, vec4(0.0, 0.0, 1.0, 0.0)).y;
  float c = cos(i_data2.w), s = sin(i_data2.w), l = length(i_data3.xyz); vec2 p = a_position.xy; vec3 m;
  if (l > 1e-4) { vec3 t = i_data3.xyz / l, w = cross(t, i_data0.xyz - u_oeil.xyz); w /= max(length(w), 1e-4); m = i_data0.xyz + t * (p.x * (l + i_data0.w)) + w * (p.y * i_data0.w); }
  else m = i_data0.xyz + (dx * (p.x * c - p.y * s) + dy * (p.x * s + p.y * c)) * i_data0.w;
  v_monde = m; v_uv = p; v_color0 = i_data1; v_perso = i_data2; gl_Position = mul(u_viewProj, vec4(m, 1.0));
}
