$input v_monde, v_uv, v_color0, v_normale, v_perso, v_splat
// Matériaux des armes : photos (couleur, relief, rugosité) + usure : le métal nu paraît aux arêtes et sous les rayures, le bois s'éclaircit, la crasse se loge dans les creux.
#include <bgfx_shader.sh>
#include "lueurs.sh"
SAMPLER2DARRAY(s_armeCouleur, 0); SAMPLER2DARRAY(s_armeNormale, 1); SAMPLER2DARRAY(s_armeRugosite, 2);
uniform vec4 u_soleil, u_couleurSoleil, u_ciel, u_sol, u_brouillard, u_oeil, u_params, u_mode, u_arme;   // u_arme : couche de la rouille, couche de l'usure
void main() {
  if (u_mode.x > 0.5) { gl_FragColor = vec4(v_perso.yyy, 1.0 / max(0.1, length(v_monde - u_oeil.xyz))); return; }   // FLIR : température
  float genre = floor(v_splat.x + 0.5), metal = v_splat.y, couche = floor(v_splat.z + 0.5), occ = v_color0.x, arete = v_color0.y, age = v_perso.z;
  vec3 vue = u_oeil.xyz - v_monde, dx = dFdx(v_monde), dy = dFdy(v_monde), g = cross(dx, dy); if (dot(g, vue) < 0.0) g = -g;
  vec3 n = normalize(v_normale); if (dot(n, normalize(g + vec3_splat(1e-20))) < -0.2) n = -n;
  vec2 ux = dFdx(v_uv), uy = dFdy(v_uv); vec3 py = cross(dy, n), px = cross(n, dx), t = py * ux.x + px * uy.x, b = py * ux.y + px * uy.y; float k = max(dot(t, t), dot(b, b));
  vec2 r = texture2DArray(s_armeNormale, vec3(v_uv, couche)).xy * 2.0 - 1.0; r *= step(vec2_splat(0.012), abs(r));
  if (k > 1e-20) { float f = inversesqrt(k); n = normalize(t * f * r.x + b * f * r.y + n * sqrt(max(0.05, 1.0 - dot(r, r)))); }
  vec3 c = pow(texture2DArray(s_armeCouleur, vec3(v_uv, couche)).xyz, vec3_splat(2.2)); float rug = texture2DArray(s_armeRugosite, vec3(v_uv, couche)).x;
  vec3 u = texture2DArray(s_armeCouleur, vec3(v_uv, u_arme.y)).xyz;          // rayures, écaillage, traces
  float nu = smoothstep(0.42, 0.95, arete * (0.25 + 0.5 * age + 0.9 * u.y) + u.x * (0.55 + 0.7 * age)), lisse = 0.0;
  if (genre < 0.5) { nu *= 0.55 + 0.45 * age; c = mix(c, vec3(0.42, 0.41, 0.39), nu); metal = mix(metal, 1.0, nu); rug = mix(rug, 0.34, nu); }
  else if (genre > 1.5 && genre < 2.5) { nu *= 0.3 + 0.4 * age; c = mix(c, vec3(0.36, 0.22, 0.12), nu); rug = mix(rug, 0.7, nu); }
  else if (genre > 2.5 && genre < 3.5) { nu *= 0.5 + 0.5 * age; c = mix(c, vec3(0.17, 0.17, 0.165), nu); metal = mix(metal, 1.0, nu); rug = mix(rug, 0.38, nu); }
  else if (genre > 3.5 && genre < 4.5) { nu *= 0.3; c = mix(c, vec3(0.2, 0.19, 0.18), nu); rug = mix(rug, 0.7, nu); }
  else if (genre > 5.5) { lisse = 1.0; c = vec3(0.004, 0.005, 0.008); metal = 0.0; rug = 0.06; }   // verre traité
  if (genre < 1.5 || (genre > 2.5 && genre < 3.5)) { float ro = smoothstep(0.62, 0.95, (1.0 - occ) * 0.8 + u.y * 0.35 + age * 0.45 - 0.25) * age; c = mix(c, pow(texture2DArray(s_armeCouleur, vec3(v_uv, u_arme.x)).xyz, vec3_splat(2.2)), ro); metal *= 1.0 - ro; rug = mix(rug, 0.9, ro); }
  if (lisse < 0.5) { float crasse = clamp((1.0 - occ) * (0.35 + 0.65 * u.z) * (0.4 + 0.8 * age), 0.0, 1.0); c *= 1.0 - 0.6 * crasse; rug = clamp(rug + 0.18 * crasse - 0.08 * u.z * metal, 0.08, 1.0); }
  // lumière : diffuse dans l'espace de l'écran, comme le reste de la scène ; reflets de Cook-Torrance (GGX) ; ciel et sol réfléchis selon la rugosité
  vec3 v = normalize(vue), s = normalize(u_soleil.xyz), h = normalize(s + v), l = reflect(-v, n); float nl = max(dot(n, s), 0.0) * ombre(v_monde, normalize(v_normale)), nv = max(dot(n, v), 0.02), nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0);
  float a = max(rug * rug, 0.004), a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0, D = a2 / (3.14159 * d * d), kv = a * 0.5, G = 0.25 / ((nl * (1.0 - kv) + kv) * (nv * (1.0 - kv) + kv)); vec3 f0 = mix(vec3_splat(0.04), c, metal), F = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
  if (lisse > 0.5) f0 = mix(vec3(0.10, 0.05, 0.16), vec3(0.03, 0.10, 0.07), nv);                                                                          // couche antireflet : violette de biais, verte de face
  vec3 dif = pow(c * (1.0 - metal), vec3_splat(1.0 / 2.2)) * (u_couleurSoleil.xyz * nl + mix(u_sol.xyz, u_ciel.xyz, n.y * 0.5 + 0.5) * occ + lueurs(v_monde, n));
  float haut = smoothstep(-0.15 - rug * 0.8, 0.15 + rug * 0.8, l.y); vec3 autour = mix(u_sol.xyz * 0.7, mix(u_brouillard.xyz, u_ciel.xyz, clamp(l.y, 0.0, 1.0)), haut);
  vec4 e = rug * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04); float e4 = min(e.x * e.x, exp2(-9.28 * nv)) * e.x + e.y; vec2 ab = vec2(-1.04, 1.04) * e4 + e.zw;
  vec3 spec = autour * pow(max(f0 * ab.x + ab.y, vec3_splat(0.0)), vec3_splat(0.6)) * mix(1.0, occ, 0.8) + u_couleurSoleil.xyz * min(F * D * G * nl * 3.14159, vec3_splat(2.5)) * mix(0.4, 1.0, occ);
  spec += f0 * lueurs(v_monde, n) * (1.0 - rug) * 1.5; vec3 o = (dif + spec) * v_perso.x; gl_FragColor = vec4(mix(o, u_brouillard.xyz, 1.0 - exp(-length(vue) * u_params.z)), 1.0 / max(0.1, length(vue)));
}
