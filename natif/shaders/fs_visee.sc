$input v_texcoord0
// L'image vue par l'œil ou par la caméra (ecran.cpp, visee.cpp) : lunette, choc d'explosion, blessure, terre sur l'objectif, filé, halo des lumières, étalonnage, caméscope de 1987.
#include <bgfx_shader.sh>
SAMPLER2D(s_gBufferThermal, 0);
uniform vec4 u_visee[7];
// 0 : ouverture de la lunette (0 : pas de lunette), rayon de l'image en demi-hauteurs d'écran, rapport largeur / hauteur, visée (0 à 1) ; 1 : décalage de l'œil x y, verres (0 neutres, 1 jaunes, 2 bleutés), éblouissement
// 2 : style (0 net, 1 cinéma, 2 caméscope), temps, flou, netteté ; 3 : flou radial, noir, terre, rouge ; 4 : filé x y, saturation, luminosité ; 5 : soleil à l'écran x y, force, éclat reçu ; 6 : rayon du flou radial, graine de la terre
float h2(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float bruit(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i), h2(i + vec2(1.0, 0.0)), f.x), mix(h2(i + vec2(0.0, 1.0)), h2(i + vec2(1.0, 1.0)), f.x), f.y); }
vec3 lit(vec2 uv) { return texture2DLod(s_gBufferThermal, clamp(uv, 0.001, 0.999), 0.0).xyz; }
vec3 flou(vec2 uv, float r) { vec3 c = vec3_splat(0.0); for (int i = 0; i < 12; ++i) { float a = float(i) * 2.39996, k = sqrt((float(i) + 0.5) / 12.0) * r; c += lit(uv + vec2(cos(a) / u_visee[0].z, sin(a)) * k); } return c / 12.0; }
void main() {
  vec2 uv = v_texcoord0, p = (uv * 2.0 - 1.0) * vec2(u_visee[0].z, 1.0); float ouv = u_visee[0].x, vis = u_visee[0].w, style = u_visee[2].x, temps = u_visee[2].y; vec3 c; bool film = style > 1.5 && ouv <= 0.001;
  if (film) { vec2 q = uv * 2.0 - 1.0; float r2 = dot(q, q) * 0.5; uv = 0.5 + q * 0.5 * (0.86 + 0.14 * r2); }                                              // grand-angle : barillet, les bords fuient ; 0,86 garde l'image pleine
  if (ouv > 0.001) {
    float R = u_visee[0].y, r = length(p) / R, r2 = r * r; vec2 q = (uv - 0.5) * (1.0 + 0.035 * r2 * r2); float ir = 0.0045 * r2;
    vec3 im = vec3(lit(0.5 + q * (1.0 + ir)).x, lit(0.5 + q).y, lit(0.5 + q * (1.0 - ir)).z); if (r > 0.8) im = mix(im, flou(uv, 0.006), smoothstep(0.8, 1.0, r) * 0.8);
    vec3 verres = u_visee[1].z > 1.5 ? vec3(0.93, 0.98, 1.0) : u_visee[1].z > 0.5 ? vec3(1.0, 0.97, 0.84) : vec3(0.98, 0.99, 0.97); im *= verres * (1.06 - 0.22 * r2);
    float poussiere = step(0.9985, h2(floor(p * 260.0))) * 0.35 + 0.05 * step(0.992, h2(floor(p * 90.0 + 3.0))); im *= 1.0 - poussiere * (1.0 - r2 * 0.5); im += vec3(1.0, 0.93, 0.78) * u_visee[1].w * (0.25 + 0.5 * smoothstep(1.0, 0.2, length(p / R - u_visee[1].xy * 3.0)));   // soleil presque de face : voile
    float pupille = 1.0 - smoothstep(0.93, 1.06, length(p / R + u_visee[1].xy * 1.6)), bord = 1.0 - smoothstep(0.985, 1.0, r / max(0.02, ouv)); im *= pupille;
    vec3 dehors = flou(uv, 0.05) * 0.05 * (1.0 - smoothstep(1.0, 1.7, r)); float anneau = smoothstep(1.0, 1.015, r) * (1.0 - smoothstep(1.03, 1.12, r)); dehors += vec3(0.10, 0.10, 0.11) * anneau * (0.4 + 0.6 * clamp(p.y / R, 0.0, 1.0));
    c = mix(dehors, im, bord);
  } else {
    float e = smoothstep(0.55, 1.5, length(p * vec2(0.75, 1.0))) * vis; vec2 file = u_visee[4].xy; float rad = u_visee[3].x * smoothstep(0.1, max(0.15, u_visee[6].x * 1.6), length(p)), nf = dot(file, file);
    if (rad > 0.01 || nf > 1e-6) { c = vec3_splat(0.0); vec2 v = file + (0.5 - uv) * rad * 0.16; for (int i = 0; i < 8; ++i) c += lit(uv + v * (float(i) / 7.0 - 0.5 * step(1e-6, nf))); c /= 8.0; }                 // filé de la caméra et flou radial
    else if (film) { vec2 q = (uv - 0.5) * 0.0035 * dot(p, p); c = vec3(lit(uv + q).x, lit(uv).y, lit(uv - q).z); }                                         // irisation des bords
    else c = lit(uv);
    if (e > 0.02) c = mix(c, flou(uv, 0.010 * e), min(1.0, e * 4.0)); c *= 1.0 - 0.35 * e;
  }
  float fl = u_visee[2].z; if (fl > 0.01) c = mix(c, flou(uv, 0.022 * fl), min(1.0, fl * 3.0));
  float net = u_visee[2].w + (film ? 0.6 : 0.0); if (net > 0.01) { vec2 t = vec2(1.0 / 900.0 / u_visee[0].z, 1.0 / 900.0) * (film ? 1.6 : 1.0); vec3 m = (lit(uv + vec2(t.x, 0.0)) + lit(uv - vec2(t.x, 0.0)) + lit(uv + vec2(0.0, t.y)) + lit(uv - vec2(0.0, t.y))) * 0.25; if (ouv <= 0.001) c = max(c + (c - m) * net, vec3_splat(0.0)); }   // renforcement des contours
  if (style > 0.5) {
    vec3 halo = vec3_splat(0.0); float phi = 6.28318 * fract(52.9829 * fract(dot(gl_FragCoord.xy, vec2(0.06711, 0.00584)))); for (int i = 0; i < 16; ++i) { float a = float(i) * 2.39996 + phi, k = sqrt((float(i) + 0.5) / 16.0) * 0.055; vec3 s = lit(uv + vec2(cos(a) / u_visee[0].z, sin(a)) * k); halo += s * smoothstep(0.80, 1.0, max(s.x, max(s.y, s.z))) * (1.0 - k * 9.0); } halo /= 16.0; c += halo * vec3(1.15, 0.95, 0.75) * 0.9;   // les lumières débordent
    vec2 so = (u_visee[5].xy - p); float ds = length(so); c += vec3(1.0, 0.86, 0.62) * u_visee[5].z * (0.55 * exp(-ds * 2.2) + 0.7 * exp(-ds * 9.0)); if (film) c += vec3(1.0, 0.9, 0.8) * u_visee[5].z * step(abs(so.x + p.x), u_visee[0].z) * step(abs(so.y + p.y), 1.0) * exp(-abs(so.x) * 60.0) * 0.35;   // soleil ; tube de prise de vue : barre verticale
  }
  float l = dot(c, vec3(0.30, 0.59, 0.11)); c *= 1.0 + u_visee[5].w * 0.9;
  if (style > 0.5 && !film) { c = mix(vec3_splat(l), c, 0.80); c = mix(c * vec3(0.93, 0.98, 1.04), c * vec3(1.07, 1.01, 0.90), smoothstep(0.1, 0.7, l)); c = mix(c, c * c * (3.0 - 2.0 * clamp(c, 0.0, 1.0)), 0.45); c *= 1.14 - 0.18 * dot(uv - 0.5, uv - 0.5) * 2.0; c += (h2(uv * 900.0 + fract(temps) * 71.0) - 0.5) * 0.022; }   // ombres froides, lumières chaudes et poussiéreuses, grain
  if (film) {
    float ligne = floor(uv.y * 576.0), trame = mod(ligne + floor(temps * 50.0), 2.0); vec2 b = vec2(floor(uv.x * 360.0), ligne); float g = h2(b + fract(temps * 25.0) * 311.0) - 0.5, g3 = h2(b.yx * 0.5 + fract(temps * 25.0) * 97.0) - 0.5, ombre = 1.0 - smoothstep(0.0, 0.5, l);
    c = mix(vec3_splat(l), c, 0.72); c = (c - 0.05) * 1.18 + 0.03; c = mix(c, vec3_splat(1.0), smoothstep(0.86, 1.05, l) * 0.5); c *= vec3(0.97, 1.02, 0.98); c += vec3(g + g3 * 0.6, g, g - g3 * 0.6) * (0.030 + 0.055 * ombre); c *= 0.975 + 0.025 * trame;            // blancs brûlés, noirs relevés, neige dans les ombres, lignes
    float bande = step(0.9965, h2(vec2(ligne, floor(temps * 12.0)))) * step(0.55, h2(vec2(floor(temps * 12.0), 4.0))); c = mix(c, vec3_splat(0.75), bande * 0.35 * step(0.4, bruit(vec2(uv.x * 30.0, ligne)))); c *= 1.0 - 0.42 * smoothstep(0.7, 2.0, length(p));                          // bande abîmée par endroits, coins sombres
  }
  l = dot(c, vec3(0.30, 0.59, 0.11)); c = mix(vec3_splat(l), c, u_visee[4].z) * u_visee[4].w; float rg = u_visee[3].w * (0.25 + 0.75 * smoothstep(0.35, 1.6, length(p))); c = vec3(c.x + rg * (0.25 + 0.5 * l), c.y * (1.0 - rg * 0.45), c.z * (1.0 - rg * 0.45));
  float te = u_visee[3].z; if (te > 0.01) { vec2 q = p * 2.2 + u_visee[6].y; float m = bruit(q * 1.3) * 0.5 + bruit(q * 2.9 + 5.0) * 0.32 + bruit(q * 6.1 + 9.0) * 0.18; m = smoothstep(0.66 - 0.06 * te, 0.86, m + 0.13 * length(p) - 0.10); c = mix(c, vec3(0.286, 0.282, 0.188) * (0.35 + 0.75 * bruit(q * 4.0)) * (0.45 + 0.8 * l), m * te * 0.95); }   // terre projetée
  gl_FragColor = vec4(c * (1.0 - u_visee[3].y), 1.0);
}
