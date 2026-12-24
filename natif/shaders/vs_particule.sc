$input a_position, i_data0, i_data1, i_data2, i_data3, i_data4
$output v_monde, v_uv, v_color0, v_perso, v_splat, v_texcoord0, v_local, v_nlocal
// Particules face à l'œil : i_data0 centre et demi-taille ; 1 couleur ; 2 sorte, âge (0 à 1), graine, angle ; 3 étirement (m), éclat × 4 (+100 : additif, +200 : tôle) ou force de réfraction.
#include <bgfx_shader.sh>
uniform vec4 u_oeil;
void main() {
  vec3 dx, dy; dx.x = mul(u_view, vec4(1.0, 0.0, 0.0, 0.0)).x; dx.y = mul(u_view, vec4(0.0, 1.0, 0.0, 0.0)).x; dx.z = mul(u_view, vec4(0.0, 0.0, 1.0, 0.0)).x;
  dy.x = mul(u_view, vec4(1.0, 0.0, 0.0, 0.0)).y; dy.y = mul(u_view, vec4(0.0, 1.0, 0.0, 0.0)).y; dy.z = mul(u_view, vec4(0.0, 0.0, 1.0, 0.0)).y;
  float c = cos(i_data2.w), s = sin(i_data2.w), l = length(i_data3.xyz); vec2 p = a_position.xy; vec3 m;
  float code = i_data3.w, mode = i_data2.x < 7.5 ? floor(code / 100.0) : 0.0; bool image = i_data2.x > 7.9 && i_data4.z > 0.0; v_splat = vec4(i_data2.x < 7.5 ? (code - mode * 100.0) * 0.25 : code, mode, l > 1e-4 ? (l + i_data0.w) / max(i_data0.w, 1e-3) : 1.0, 0.0); v_texcoord0 = vec2(p.x * c - p.y * s, p.x * s + p.y * c);
  if (fract(i_data2.x) > 0.2) m = i_data0.xyz + vec3(p.x, 0.0, p.y) * i_data0.w;   // onde couchée sur le sol
  else if (l > 1e-4) { vec3 t = i_data3.xyz / l, w = cross(t, i_data0.xyz - u_oeil.xyz); w /= max(length(w), 1e-4); m = i_data0.xyz + t * (p.x * (l + i_data0.w)) + w * (p.y * i_data0.w); }
  else m = i_data0.xyz + (dx * (p.x * c - p.y * s) + dy * (p.x * s + p.y * c)) * i_data0.w;
  v_monde = m; v_uv = p; v_color0 = i_data1; v_perso = vec4(i_data2.xyz, i_data0.w); v_local = vec3_splat(0.0); v_nlocal = vec3_splat(0.0);
  if (image) {   // image d'origine : case de l'atlas (pixels), case suivante, fondu entre les deux ; code : mélange × 1000 (0 alpha, 1 additif, 2 couleur) + diffus × 9 × 100 + éclat × 4
    float mel = floor(code / 1000.0), dif = floor((code - mel * 1000.0) / 100.0); v_splat = vec4((code - mel * 1000.0 - dif * 100.0) * 0.25, mel, dif / 9.0, 1.0); vec2 t = l > 1e-4 && fract(i_data2.x) < 0.2 ? vec2(p.y, -p.x) : vec2(p.x, -p.y); t = (t * 0.5 + 0.5) * i_data4.zw; float x1 = floor(i_data2.z / 4096.0); v_local = vec3(i_data4.xy + t, i_data2.y); v_nlocal = vec3(vec2(x1, i_data2.z - x1 * 4096.0) + 0.5 + t, 0.0); }
  gl_Position = mul(u_viewProj, vec4(m, 1.0));
}
