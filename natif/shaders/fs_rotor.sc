$input v_monde, v_uv, v_color0, v_perso
// Pales floues : à chaque rayon, part de la pose pendant laquelle une pale cache le fond. À l'arrêt ce serait la pale nette ; Crysis échange de même l'opacité des pales contre un disque « motion_blur ».
#include <bgfx_shader.sh>
SAMPLER2D(s_scene, 0);
uniform vec4 u_couleurSoleil, u_ciel, u_brouillard, u_oeil, u_params, u_mode;
void main() {
  float d = length(v_uv), r = d * v_perso.z; if (d > 1.0 || d < v_color0.y) discard; float pas = 6.28318 / v_perso.x, demi = v_perso.y * 0.5 / max(r, 0.05), arc = abs(v_color0.x), t = atan2(v_uv.y, v_uv.x) * sign(v_color0.x);   // la pale est en 0 à la fin de la pose, à −arc au début
  float a = 0.0; for (int i = -2; i < 3; ++i) { float c = mod(t, pas) + float(i) * pas; float g = max(c - demi, -arc), h = min(c + demi, 0.0); a += clamp((h - g) / arc, 0.0, 1.0); } a = clamp(a, 0.0, 1.0);
  a *= smoothstep(1.0, 0.985, d) * v_color0.z; float ici = length(v_monde - u_oeil.xyz), prof = texture2D(s_scene, gl_FragCoord.xy * u_viewTexel.xy).w; if (prof * ici > 1.0 || a < 0.003) discard;
  vec3 c = vec3(0.055, 0.057, 0.055) * (u_ciel.xyz + u_couleurSoleil.xyz * 0.8); if (d > 0.965) c = mix(c, vec3(0.62, 0.50, 0.12) * (u_ciel.xyz + u_couleurSoleil.xyz * 0.6), 0.7); if (u_mode.x > 0.5) c = vec3_splat(0.35);   // bouts de pale jaunes
  c = mix(c, u_brouillard.xyz, 1.0 - exp(-ici * u_params.z)); gl_FragColor = vec4(c * a, a);
}
