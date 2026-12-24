$input v_monde, v_uv, v_color0, v_perso, v_splat, v_texcoord0, v_local, v_nlocal
// Flammes, fumées, étincelles, terre : images de Crysis lues dans l'atlas local ; à défaut, formes et bruit calculés ici. Sortie prémultipliée : une flamme ajoute, une fumée couvre. Sortes : effets.hpp.
#include <bgfx_shader.sh>
SAMPLER2D(s_atlas, 1); SAMPLER2D(s_scene, 0);   // alpha : inverse de la distance de ce qui est déjà peint ; une fumée se fond dans le sol au lieu de le couper
uniform vec4 u_couleurSoleil, u_ciel, u_brouillard, u_oeil, u_params, u_mode;
float h2(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float bruit(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i), h2(i + vec2(1.0, 0.0)), f.x), mix(h2(i + vec2(0.0, 1.0)), h2(i + vec2(1.0, 1.0)), f.x), f.y); }
float nuage(vec2 p) { return bruit(p) * 0.5 + bruit(p * 2.1 + 7.0) * 0.28 + bruit(p * 4.3 + 19.0) * 0.15 + bruit(p * 9.0 + 31.0) * 0.07; }
void main() {
  float emi = v_splat.x, additif = step(0.5, v_splat.y) * step(v_splat.y, 1.5), sorte = floor(v_perso.x + 0.1), age = v_perso.y, d = length(v_uv), feu = 0.0, a; vec3 c = v_color0.xyz; vec2 q = v_uv * vec2(v_splat.z, 1.0) * 1.7 + vec2(v_perso.z * 37.0, v_perso.z * 91.0);   // un nuage étiré garde un grain à l'échelle
 
  if (sorte > 7.5) {                                                         // 8 image d'origine
    vec4 t = texture2D(s_atlas, v_local.xy / 4096.0); if (v_local.z > 0.01) t = mix(t, texture2D(s_atlas, v_nlocal.xy / 4096.0), v_local.z); float mel = v_splat.y; if (mel < 0.5 && emi < 0.5) t.xyz = pow(max(t.xyz, vec3_splat(0.001)), vec3_splat(0.72)); t.xyz *= t.w; c = t.xyz * c * v_color0.w;
    if (mel > 0.5) c *= 0.5 + 0.22 * min(emi, 5.0) + u_ciel.xyz * v_splat.z * 0.2; else c *= (mix(vec3_splat(dot(u_ciel.xyz, vec3(0.3, 0.5, 0.2))), u_ciel.xyz, 0.25) * 1.05 + u_couleurSoleil.xyz * 0.75) * v_splat.z + min(emi, 3.0) * 0.8;   // le ciel compte surtout par son intensité : une fumée réelle est neutre ou brune, pas bleue
   
    a = mel < 0.5 ? t.w * v_color0.w : mel < 1.5 ? 0.0 : clamp(max(c.x, max(c.y, c.z)), 0.0, 1.0); float vu = v_color0.w * max(t.w, max(t.x, max(t.y, t.z)));
    float prof = texture2D(s_scene, gl_FragCoord.xy * u_viewTexel.xy).w, ici = length(v_monde - u_oeil.xyz), fond = prof > 1e-5 ? 1.0 / prof : 1e5, k = v_perso.w < 0.25 ? step(ici, fond) : clamp((fond - ici) / max(0.05, min(v_perso.w, 6.0) * 0.45) + (fract(v_perso.x) > 0.2 ? 0.5 : 0.0), 0.0, 1.0) * step(ici, fond + 0.02) * (v_perso.w > 0.5 ? smoothstep(0.3, 0.3 + v_perso.w * 0.6, ici) : 1.0);
    if (vu * k < 0.004) discard; if (u_mode.x > 0.5) { gl_FragColor = vec4(vec3_splat(mel > 0.5 || emi > 0.5 ? 1.0 : 0.35) * vu * k, vu * k); return; } float b = 1.0 - exp(-ici * u_params.z); c = mel < 0.5 ? mix(c, u_brouillard.xyz * a, b) : c * (1.0 - b * 0.7); gl_FragColor = vec4(c * k, a * k); return;
  }
  if (sorte < 0.5) {                                                         // 0 flamme : du blanc au rouge, puis à la suie, rongée par le bruit
    float b = nuage(q + vec2(0.0, -age * 1.5)), m = clamp(1.25 - d * 1.15 - (1.0 - b) * (0.45 + age * 1.1), 0.0, 1.0); a = smoothstep(0.0, 0.25, m) * v_color0.w; float ch = clamp(m * 2.0 - age * 0.9, 0.0, 1.0);
    c = mix(mix(vec3(0.20, 0.10, 0.06), vec3(1.0, 0.38, 0.06), smoothstep(0.0, 0.35, ch)), vec3(1.0, 0.92, 0.66), smoothstep(0.35, 0.9, ch)) * (0.7 + 0.9 * ch); feu = clamp(ch * 1.4, 0.0, 1.0); c *= mix(vec3_splat(1.0), v_color0.xyz, 0.55) * (1.0 + 0.30 * emi * ch);
  } else if (sorte < 1.5) {                                                  // 1 fumée : éclairée par le ciel et le soleil
    float b = nuage(q), m = clamp(1.0 - d - (1.0 - b) * (0.75 + 0.45 * clamp(v_splat.z - 1.3, 0.0, 1.0)), 0.0, 1.0); a = smoothstep(0.0, 0.4, m) * v_color0.w; vec3 r = normalize(vec3(v_uv, sqrt(max(0.05, 1.0 - d * d)))); c *= (u_ciel.xyz * 0.9 + u_couleurSoleil.xyz * (0.35 + 0.35 * r.y)) * (0.75 + 0.5 * b) + 0.15 * emi; feu = additif * 0.8;
  } else if (sorte < 2.5) { a = pow(clamp(1.0 - abs(v_uv.y), 0.0, 1.0), 1.5) * clamp(1.0 - v_uv.x * v_uv.x, 0.0, 1.0) * v_color0.w; c = mix(c * vec3(1.0, 0.72, 0.40), vec3(1.0, 0.95, 0.80), a * a) * (1.0 + 0.45 * emi); feu = 1.0; }                                        // 2 étincelle, traînée
  else if (sorte < 3.5 && v_perso.w > 0.7) { a = pow(clamp(1.0 - d, 0.0, 1.0), 2.2) * v_color0.w; c = mix(c * vec3(1.0, 0.70, 0.40), vec3(1.0, 0.94, 0.78), pow(clamp(1.0 - d * 1.6, 0.0, 1.0), 2.0)) * (0.45 + 0.10 * min(emi, 6.0)) * min(1.0, 9.0 / v_perso.w); feu = 1.0; }   // 3 lueur ; très large, elle s'étale au lieu d'aveugler : disque doux
  else if (sorte < 3.5) { float o = atan2(v_uv.y, v_uv.x), e = 0.45 + 0.35 * abs(sin(o * 2.5 + v_perso.z * 9.0)) + 0.2 * bruit(vec2(o * 3.0, v_perso.z * 50.0)); a = pow(clamp(1.0 - d / e, 0.0, 1.0), 0.8) * v_color0.w; c = mix(c, vec3(1.0, 0.97, 0.85), clamp(1.0 - d * 2.5, 0.0, 1.0)) * (1.0 + 0.4 * emi); feu = 1.0; }   // 3 flamme de bouche en étoile
  else if (sorte < 4.5) { float b = nuage(vec2(atan2(v_uv.y, v_uv.x) * 3.0, v_perso.z * 40.0)); a = smoothstep(0.55, 0.88, d) * (1.0 - smoothstep(0.88, 1.0, d)) * (0.5 + b) * v_color0.w * 0.55; c *= u_ciel.xyz * 0.8 + u_couleurSoleil.xyz * 0.5; }   // 4 couronne de poussière chassée par l'onde
  else if (sorte < 5.5) { float b = bruit(q * 2.0); a = step(d, 0.55 + 0.4 * b) * v_color0.w; if (v_splat.y > 1.5) c = vec3(0.10, 0.095, 0.09); c *= (u_ciel.xyz + u_couleurSoleil.xyz * 0.5) * (0.6 + 0.6 * b); }   // 5 motte, éclat de tôle noirci
  else if (sorte < 6.5) { float b = nuage(q * vec2(0.7, 1.6) + 3.0), g = bruit(q * 9.0), m = clamp(1.15 - d - (1.0 - b) * 0.95, 0.0, 1.0); a = smoothstep(0.02, 0.22, m) * (0.55 + 0.45 * step(0.35, g)) * v_color0.w; c *= (u_ciel.xyz * 0.8 + u_couleurSoleil.xyz * 0.5) * (0.55 + 0.7 * b); }   // 6 gerbe : terre ou eau projetée, bord déchiqueté
  else { float x = v_uv.x * 0.5 + 0.5, y = abs(v_uv.y) / (1.0 - 0.40 * x), co = pow(clamp(1.0 - y * 1.7, 0.0, 1.0), 1.5) * (1.0 - x), dia = co * pow(0.5 + 0.5 * cos(x * 44.0), 3.0) * smoothstep(0.02, 0.10, x);
    a = pow(clamp(1.0 - y * y, 0.0, 1.0), 2.0) * smoothstep(0.0, 0.03, x) * pow(1.0 - x, 1.2) * v_color0.w * 0.6; c = (mix(mix(vec3(0.45, 0.50, 0.95), vec3(1.0, 0.45, 0.16), smoothstep(0.02, 0.30, x)), vec3(1.0, 0.86, 0.66), co) + vec3(1.0, 0.80, 0.55) * dia * 1.6) * (0.9 + 0.35 * emi); feu = 1.0; }   // 7 jet de tuyère
  float prof = texture2D(s_scene, gl_FragCoord.xy * u_viewTexel.xy).w, ici = length(v_monde - u_oeil.xyz), fond = prof > 1e-5 ? 1.0 / prof : 1e5; bool plein = (sorte > 1.5 && sorte < 2.5) || (sorte > 4.5 && sorte < 5.5);
  a *= plein ? step(ici, fond) : clamp((fond - ici) / max(0.05, min(v_perso.w, 6.0) * 0.45) + (sorte > 3.5 && sorte < 4.5 ? 0.4 : 0.0), 0.0, 1.0) * step(ici, fond + 0.02) * (v_perso.w > 0.5 ? smoothstep(0.3, 0.3 + v_perso.w * 0.6, ici) : 1.0);
  if (a < 0.004) discard;
  if (u_mode.x > 0.5) { float th = feu > 0.05 ? 1.0 : mix(0.75, 0.15, age); gl_FragColor = vec4(vec3_splat(th) * a, a); return; }
  float br = 1.0 - exp(-length(v_monde - u_oeil.xyz) * u_params.z); c = mix(c, u_brouillard.xyz, br * (1.0 - feu)); gl_FragColor = vec4(c * a, a * (1.0 - feu * 0.85));
}
