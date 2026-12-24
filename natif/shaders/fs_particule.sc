$input v_monde, v_uv, v_color0, v_perso, v_splat, v_texcoord0, v_local, v_nlocal
// Particules de Just Cause 4 : planche animée, fondu entre deux images, éclairage de volume, émission lue dans la rampe d'explosion. Sortie prémultipliée : ce qui brille s'ajoute, ce qui fume couvre.
#include <bgfx_shader.sh>
SAMPLER2D(s_atlas, 1); SAMPLER2D(s_scene, 0);   // alpha : inverse de la distance de ce qui est déjà peint ; une fumée se fond dans le sol au lieu de le couper
uniform vec4 u_soleil, u_couleurSoleil, u_ciel, u_brouillard, u_oeil, u_params, u_mode, u_rampe[32];
void main() {
  vec4 t = mix(texture2D(s_atlas, v_local.xy), texture2D(s_atlas, v_nlocal.xy), v_perso.w); float add = v_perso.z, a = (v_perso.y > 0.5 ? t.z : t.w) * v_color0.w; vec3 c;
  vec3 vue = u_oeil.xyz - v_monde; float ici = length(vue); vue /= max(ici, 1e-3); vec3 y = v_splat.xyz, x = normalize(cross(y, vue) + vec3(1e-5, 0.0, 0.0)), n = normalize(vue * 0.8 + x * v_uv.x + y * v_uv.y);   // boule de fumée : la normale s'écarte du centre
  vec3 lum = mix(vec3_splat(dot(u_ciel.xyz, vec3(0.3, 0.5, 0.2))), u_ciel.xyz, 0.3) * (0.85 + 0.25 * n.y) + u_couleurSoleil.xyz * (0.30 + 0.55 * max(0.0, dot(n, u_soleil.xyz)));
  if (v_perso.y > 0.5) {                                                     // planche « dea » : diffus, émission, alpha : rouge = matière, vert = chaleur, bleu = densité
    float ch = clamp(t.y * v_splat.w, 0.0, 1.0) * 31.0; int k = int(ch); vec3 r = mix(u_rampe[k].xyz, u_rampe[min(k + 1, 31)].xyz, ch - floor(ch)); c = vec3_splat(t.x) * v_color0.xyz * lum * a + r * r * 5.0 * a * smoothstep(0.0, 2.0, ch); a *= 1.0 - 0.35 * smoothstep(4.0, 20.0, ch);
  } else { vec3 vif = t.xyz * v_color0.xyz * (0.55 + 0.45 * sqrt(max(v_splat.w, 0.0))), mat = t.xyz * v_color0.xyz * lum * 1.6; float al = v_splat.w > 1.5 ? 1.0 : add; c = mix(mat, vif * 1.5, al) * a; a *= 1.0 - add; }
  float prof = texture2D(s_scene, gl_FragCoord.xy * u_viewTexel.xy).w, fond = prof > 1e-5 ? 1.0 / prof : 1e5, g = v_perso.x, k = g < 0.12 ? step(ici, fond) : clamp((fond - ici) / max(0.05, min(g, 5.0) * 0.4) + 0.12, 0.0, 1.0) * step(ici, fond + 0.02) * (g > 0.5 ? smoothstep(0.25, 0.25 + g * 0.5, ici) : 1.0);
  float vu = max(a, max(c.x, max(c.y, c.z))) * k; if (vu < 0.004) discard; if (u_mode.x > 0.5) { gl_FragColor = vec4(vec3_splat(max(add, v_perso.y) > 0.5 ? 1.0 : 0.35) * vu, a * k); return; }
  float b = 1.0 - exp(-ici * u_params.z); c = mix(c, u_brouillard.xyz * a, b * (a > 0.02 ? 1.0 : 0.0)) * (a > 0.02 ? 1.0 : 1.0 - 0.7 * b); gl_FragColor = vec4(c * k, a * k);
}
