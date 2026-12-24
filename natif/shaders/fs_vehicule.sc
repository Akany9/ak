$input v_monde, v_uv, v_color0, v_normale, v_perso, v_splat, v_local, v_nlocal
// Matériaux des véhicules : photos CC0 (couleur, relief, rugosité) projetées sur la pièce ; laque teintée sous vernis, farinée par le soleil, écaillée aux arêtes jusqu'à l'apprêt puis au métal, rouille, coulures, latérite, tôle froissée, carcasse brûlée ; vitres en seconde passe.
#include <bgfx_shader.sh>
#include "lueurs.sh"
SAMPLER2DARRAY(s_armeCouleur, 0); SAMPLER2DARRAY(s_armeNormale, 1); SAMPLER2DARRAY(s_armeRugosite, 2); SAMPLER2D(s_etat, 3);
uniform vec4 u_soleil, u_couleurSoleil, u_ciel, u_sol, u_brouillard, u_oeil, u_params, u_mode, u_arme;   // u_arme : seconde passe (vitres, ombre), temps
// etat(76) : rugosité de la laque, rugosité, réflectance et épaisseur du vernis (0 : peinture mate) ; etat(77) : rugosité, réflectance, poussière du verre. Civils : valeurs EXTRAITES de Watch Dogs 2 (g1_vehicule_apparence). F0 = 0,16 r², DÉDUIT
#define COUCHE(n) (couche > float(n) - 0.5 && couche < float(n) + 0.5)
#if BGFX_SHADER_LANGUAGE_GLSL
#define texture2DArrayGrad(t, c, x, y) textureGrad(t, c, x, y)
#else
#define texture2DArrayGrad(t, c, x, y) t.m_texture.SampleGrad(t.m_sampler, c, x, y)
#endif
vec4 lireEtat(float c, float rang) { return texture2DLod(s_etat, vec2((c + 0.5) / 80.0, (rang + 0.5) / 256.0), 0.0); }
#define etat(c) lireEtat(c, floor(v_color0.w + 0.5))
float h3(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yzx + 33.33); return fract((p.x + p.y) * p.z); }
float bruit(vec3 p) { vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(mix(h3(i), h3(i + vec3(1.0, 0.0, 0.0)), f.x), mix(h3(i + vec3(0.0, 1.0, 0.0)), h3(i + vec3(1.0, 1.0, 0.0)), f.x), f.y), mix(mix(h3(i + vec3(0.0, 0.0, 1.0)), h3(i + vec3(1.0, 0.0, 1.0)), f.x), mix(h3(i + vec3(0.0, 1.0, 1.0)), h3(i + vec3(1.0, 1.0, 1.0)), f.x), f.y), f.z); }
vec3 autour(vec3 l, float rug) {   // ce que la tôle reflète : ciel, bande d'horizon, arbres et toits au loin, sol
  float haut = smoothstep(-0.06 - rug * 0.8, 0.06 + rug * 0.8, l.y); vec3 sol = vec3(0.40, 0.46, 0.26) * (u_couleurSoleil.xyz * max(u_soleil.y, 0.0) + u_ciel.xyz), c = mix(sol, mix(u_brouillard.xyz * 1.06, max(u_ciel.xyz * 1.12, u_brouillard.xyz * vec3(0.80, 0.90, 1.05)), clamp(l.y * 1.25, 0.0, 1.0)), haut);   // le sol tel qu'on le voit, éclairé
  float a = atan2(l.x, l.z), cime = 0.05 + 0.05 * sin(a * 7.0) + 0.035 * sin(a * 17.0 + 1.3) + 0.02 * sin(a * 41.0), arbres = smoothstep(cime + 0.02 + rug * 0.5, cime - 0.02 - rug * 0.5, l.y) * smoothstep(-0.10 - rug, 0.0, l.y); return mix(c, c * vec3(0.42, 0.45, 0.36), arbres * (1.0 - rug) * 0.85);
}
float ggx(float nh, float nl, float nv, float rug) { float a = max(rug * rug, 0.003), a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0, k = a * 0.5; return a2 / (3.14159 * d * d) * 0.25 / ((nl * (1.0 - k) + k) * (nv * (1.0 - k) + k)); }
void main() {
  float couche = floor(v_splat.z + 0.5), occ = v_splat.x, arete = v_splat.y, alt = v_splat.w, drap = floor(v_perso.x + 0.5), froisse = v_perso.y;
  vec3 vue = u_oeil.xyz - v_monde; float dist = length(vue), brume = 1.0 - exp(-dist * u_params.z); vec4 V = etat(72.0), Pe = etat(76.0), Ve = etat(77.0); if (drap > 255.5 && couche < 200.0 && length(v_local - v_color0.xyz) > v_perso.z) discard;   // rotor lancé : ses pales sont peintes floues par fs_rotor.sc, il ne reste que le moyeu ; v_color0 : pivot, v_perso.z : rayon du moyeu
  if (couche < 200.0 && v_perso.w < 0.5) { vec3 lo = etat(78.0).xyz, hi = etat(79.0).xyz, q = v_local + (vec3(bruit(v_local * 5.0), bruit(v_local * 5.0 + 7.0), bruit(v_local * 5.0 + 19.0)) - 0.5) * 0.35; if (any(lessThan(q, lo)) || any(greaterThan(q, hi))) discard; }   // morceau d'appareil : la tôle déchirée au bord de sa boîte
  // saleté, brûlé, âge, motif
  if (couche > 200.0 && couche < 220.0) {   // impact de balle : trou, bord de métal nu, peinture éclatée
    float r = length(v_uv), a = atan2(v_uv.y, v_uv.x), b = 0.62 + 0.16 * sin(a * 5.0 + drap) + 0.10 * sin(a * 11.0 + drap * 2.3); if (u_mode.x > 0.5 || r > b) discard; float trou = 1.0 - smoothstep(0.20, 0.27, r), nu = 1.0 - smoothstep(0.42, 0.50, r), lum = 0.35 + 0.65 * max(dot(normalize(v_normale), normalize(u_soleil.xyz)), 0.0);
    vec3 m = mix(vec3(0.24, 0.21, 0.18), vec3(0.62, 0.61, 0.59) * (0.75 + 0.35 * sin(a + 0.8)), nu); m = mix(m * (u_ciel.xyz + u_couleurSoleil.xyz * 0.6) * lum, vec3_splat(0.006), trou); float op = smoothstep(b, b - 0.10, r); gl_FragColor = vec4(mix(m, u_brouillard.xyz, brume) * op, op); return; }
  if (couche > 200.0) { vec2 q = abs(v_uv); float o = (1.0 - smoothstep(0.55, 1.0, q.x)) * (1.0 - smoothstep(0.70, 1.0, q.y)); gl_FragColor = vec4(0.0, 0.0, 0.0, u_mode.x > 0.5 ? 0.0 : v_perso.z * o * (1.0 - brume)); return; }   // ombre de contact
  float phares = mod(drap, 2.0), frein = mod(floor(drap / 2.0), 2.0), casse = mod(floor(drap / 4.0), 2.0), eclat = mod(floor(drap / 8.0), 2.0), allume = mod(floor(drap / 16.0), 2.0), fele = mod(floor(drap / 32.0), 2.0), cligno = v_local.x > 0.0 ? mod(floor(drap / 64.0), 2.0) : mod(floor(drap / 128.0), 2.0);
  if (u_mode.x > 0.5) { float t = v_perso.z; if (couche < 1.5) t *= 0.75; if (COUCHE(6)) t = 0.25; gl_FragColor = vec4(vec3_splat(t), 1.0 / max(dist, 0.1)); return; }   // FLIR
  vec3 dx = dFdx(v_monde), dy = dFdy(v_monde), g = cross(dx, dy); if (dot(g, vue) < 0.0) g = -g; g = normalize(g + vec3_splat(1e-20));
  vec3 n = normalize(v_normale); if (dot(n, g) < -0.2) n = -n; if (froisse > 0.012) n = normalize(mix(n, g, clamp(froisse * 5.0, 0.0, 0.75)));   // tôle pliée : arêtes de facettes
  // projection : le plan le plus proche de la surface, dans le repère de la pièce ; gradients continus d'un plan à l'autre
  vec3 al = abs(v_nlocal), P = v_local; vec2 uv, ux, uy; float metal, tuile = v_uv.x, plan = 0.0;
  if (v_uv.y > 9.0) { metal = clamp(v_uv.y - 10.0, 0.0, 1.0); vec3 lx = dFdx(P), ly = dFdy(P); if (al.x > al.y && al.x > al.z) { uv = P.zy; ux = lx.zy; uy = ly.zy; } else if (al.y > al.z) { uv = P.xz; ux = lx.xz; uy = ly.xz; plan = 1.0; } else { uv = P.xy; ux = lx.xy; uy = ly.xy; } uv /= tuile; ux /= tuile; uy /= tuile; }
  else { metal = 0.0; uv = v_uv; ux = dFdx(uv); uy = dFdy(uv); tuile = 0.0; }
  vec2 r = texture2DArrayGrad(s_armeNormale, vec3(uv, couche), ux, uy).xy * 2.0 - 1.0; vec3 c = pow(texture2DArrayGrad(s_armeCouleur, vec3(uv, couche), ux, uy).xyz, vec3_splat(2.2)); float rug = texture2DArrayGrad(s_armeRugosite, vec3(uv, couche), ux, uy).x;
  if (COUCHE(19)) { if (rug < 0.5) discard; float e = floor(v_uv.x * 0.5); c = e < 0.5 ? vec3(0.74, 0.72, 0.64) : e < 1.5 ? vec3_splat(0.018) : e < 2.5 ? vec3(0.42, 0.02, 0.012) : e < 3.5 ? pow(etat(73.0).xyz, vec3_splat(2.2)) : e < 4.5 ? vec3(0.72, 0.40, 0.03) : vec3_splat(0.62); rug = 0.55; r = vec2_splat(0.0); }   // inscriptions : champ de distance et encre (apercu.py, ENCRES)
  float t = max(tuile, 0.3); vec2 w = uv * t; vec3 u = texture2DArrayGrad(s_armeCouleur, vec3(w / 0.62, 23.0), ux * t / 0.62, uy * t / 0.62).xyz, u2 = texture2DArrayGrad(s_armeCouleur, vec3(w / 2.7 + 0.37, 23.0), ux * t / 2.7, uy * t / 2.7).xyz;   // rayures, écaillage, taches ; à deux échelles
  float coule = texture2DArrayGrad(s_armeCouleur, vec3(w.x * 1.9, w.y * 0.16 + 0.2, 23.0), vec2(ux.x * 1.9, ux.y * 0.16) * t, vec2(uy.x * 1.9, uy.y * 0.16) * t).z * (1.0 - plan);
  float age = V.z, sal = V.x, brule = V.y, versHaut = max(n.y, 0.0), vernis = 0.0, tache = bruit(P * 1.7 + V.z * 31.0) * 0.6 + bruit(P * 5.3) * 0.4; vec4 B = etat(74.0), S2 = etat(73.0);
  bool laque = couche < 1.5; vec3 lum = vec3_splat(0.0);
  if (laque) {
    vec3 T = couche < 0.5 ? v_color0.xyz : S2.xyz; if (couche < 0.5 && V.w > 0.5 && v_perso.w < 0.5) { if (V.w < 1.5) { if (P.y < B.y * 0.40 || P.y > B.y * 0.865) T = S2.xyz; } else { float ca = bruit(P * vec3(0.8, 1.1, 0.62) + 11.0) + 0.32 * bruit(P * 2.6); T = mix(T, S2.xyz, smoothstep(0.70, 0.73, ca)); } }   // bas et toit bicolores ; taches militaires au pistolet
    T = pow(T, vec3_splat(2.2)); c = T * clamp(c / 0.2159, 0.6, 1.5); vernis = Pe.w > 0.0 ? 1.0 : 0.0; rug = Pe.w > 0.0 ? clamp(Pe.x + (rug - 0.5) * 0.15, 0.04, 1.0) : max(rug, Pe.x);
    float farine = age * (0.25 + 0.75 * versHaut) * (0.55 + 0.9 * u2.z); c = mix(c, vec3_splat(dot(c, vec3(0.3, 0.6, 0.1))) * 0.8 + c * 0.35 + 0.03, 0.42 * farine); rug = mix(rug, 0.62, 0.8 * farine); vernis *= 1.0 - 0.85 * farine;   // le soleil mange le vernis du toit et du capot
    c *= 0.94 + 0.12 * tache;
  }
  // écaillage : arêtes, éclats de gravier en bas, plis ; apprêt, puis métal, puis rouille
  float gravier = exp(-max(alt, 0.0) * 2.6) * 0.5, puce = arete * (0.20 + 0.75 * age) * (0.45 + 1.1 * u.y) + u.y * u2.y * (0.35 * age + gravier) + froisse * 2.8 * (0.35 + u.y + u2.x * 0.6) + u.x * 0.45 * age, nu = 0.0;
  bool tole = laque || COUCHE(2) || COUCHE(5) || COUCHE(3) || COUCHE(20);
  if (tole) { float s0 = COUCHE(3) ? 0.75 : 0.52, app = smoothstep(s0, s0 + 0.06, puce); nu = smoothstep(s0 + 0.12, s0 + 0.24, puce); vec3 appret = laque ? mix(vec3(0.17, 0.055, 0.035), vec3(0.20, 0.20, 0.19), step(0.5, fract(V.z * 17.0))) : c; c = mix(c, appret, app); vernis *= 1.0 - app; rug = mix(rug, 0.72, app); c = mix(c, vec3(0.42, 0.41, 0.40), nu); metal = mix(metal, 1.0, nu); rug = mix(rug, 0.38, nu); }
  float ro = 0.0; if (tole || COUCHE(15) || COUCHE(16)) {
    float rs = 0.0; vec3 cr = pow(texture2DArrayGrad(s_armeCouleur, vec3(w / 0.5, 22.0), ux * t / 0.5, uy * t / 0.5).xyz, vec3_splat(2.2)); ro = smoothstep(0.56, 0.82, tache * 0.55 + (1.0 - occ) * 0.30 + gravier * 0.75 + age * 0.42 - 0.34 + nu * (0.15 + 0.5 * age) + u.y * 0.22) * (0.25 + 0.75 * age);
    if (COUCHE(3)) ro *= 0.45; rs = smoothstep(0.55, 0.95, coule) * smoothstep(0.35, 0.8, age) * (0.25 + 0.6 * tache) * 0.55; c = mix(c, c * vec3(0.62, 0.40, 0.26), rs * (1.0 - ro)); c = mix(c, cr, ro); metal *= 1.0 - ro; rug = mix(rug, 0.9, ro); vernis *= 1.0 - max(ro, rs * 0.6);
  }
  if (COUCHE(4)) c *= 0.75 + 0.5 * age * u2.z;   // gomme cuite
  if (COUCHE(11) || COUCHE(12)) { float us = smoothstep(0.5, 0.9, arete * 0.6 + u.y * 0.5 * age + u2.x * 0.4 * age); c = mix(c, c * 1.7 + vec3(0.05, 0.035, 0.02), us * 0.7); rug = mix(rug, 0.42, COUCHE(11) ? us * 0.5 : 0.0); c *= 0.75 + 0.35 * tache; }   // sièges lustrés, tachés
  // latérite : projetée par les roues en bas, posée à plat en haut, tassée dans les creux
  float inter = COUCHE(20) || COUCHE(12) || COUCHE(11) || COUCHE(17) || couche > 24.5 ? 0.35 : 1.0, terre = sal * inter * (exp(-max(alt, 0.0) * (2.4 - sal)) * 1.45 + 0.34 * versHaut + 0.55 * (1.0 - occ)) * (0.35 + 0.95 * mix(u.z, tache, 0.5) + 0.35 * coule); terre = COUCHE(6) || COUCHE(17) || couche > 28.5 ? terre * 0.35 : terre; float cr2 = smoothstep(0.10, 0.75, terre);
  if (cr2 > 0.004) { vec3 lat = pow(texture2DArrayGrad(s_armeCouleur, vec3(w / 0.7, 21.0), ux * t / 0.7, uy * t / 0.7).xyz, vec3_splat(2.2)); lat = mix(lat, lat * 1.5 + 0.03, versHaut * 0.5); c = mix(c, lat, cr2 * 0.93); rug = mix(rug, 0.95, cr2); metal *= 1.0 - cr2; vernis *= 1.0 - cr2; r = mix(r, r * 0.35, cr2); }
  if (brule > 0.01) {   // incendie : cloques, suie, puis tôle recuite
    float av = smoothstep(1.02 - brule * 1.15, 1.22 - brule * 1.15, tache * 0.75 + u.z * 0.3); vec3 cr = pow(texture2DArrayGrad(s_armeCouleur, vec3(w / 0.8, 22.0), ux * t / 0.8, uy * t / 0.8).xyz, vec3_splat(2.2)), suie = mix(vec3(0.012, 0.011, 0.010), vec3(0.10, 0.095, 0.09), smoothstep(0.55, 0.9, u2.z + versHaut * 0.15)); suie = mix(suie, cr * 0.8, smoothstep(0.42, 0.75, bruit(P * 2.3 + 5.0) * 0.8 + u.y * 0.4 + versHaut * 0.12) * smoothstep(0.7, 1.0, brule) * (COUCHE(4) ? 0.0 : 0.9));
    c = mix(c, suie, av); rug = mix(rug, 0.96, av); metal *= 1.0 - av; vernis *= 1.0 - av; 
    if (tole && eclat > 0.5) {   // braises : seuls les creux restent chauds, sous une croûte de cendre ; rouge sombre, orangé au cœur ; en plein soleil on ne les devine presque plus
      float rouge = etat(75.0).z, pres = 1.0 - smoothstep(0.012, 0.05, length(dx) + length(dy)), cendre = mix(0.62, smoothstep(0.30, 0.74, bruit(P * 7.0) * 0.55 + bruit(P * 19.0 + 4.0) * 0.30 + bruit(P * 47.0) * 0.15), 0.35 + 0.65 * pres);
      float foyer = smoothstep(0.52, 0.86, bruit(P * 1.7 + 3.0)) * (0.30 + 0.70 * smoothstep(0.85, 0.35, occ)) * (1.0 - 0.75 * versHaut), T = rouge * foyer * cendre * (0.88 + 0.12 * sin(u_arme.y * 1.3 + bruit(P * 2.0) * 9.0)) * av, clair = clamp(dot(u_couleurSoleil.xyz, vec3_splat(0.33)) * 1.1, 0.0, 1.0);
      lum += vec3(1.05 * T, 0.62 * T * T, 0.22 * T * T * T) * mix(1.0, 0.42, clair); }
  }
  // relief
  vec3 py = cross(dy, n), px = cross(n, dx), tg = py * ux.x + px * uy.x, bt = py * ux.y + px * uy.y; float km = max(dot(tg, tg), dot(bt, bt)); vec2 rr = r * step(vec2_splat(0.012), abs(r)) * (laque ? 0.55 + 0.9 * (1.0 - vernis) : 1.0) * clamp(1.6 - dist * 0.02, 0.25, 1.0); vec3 lisse = n;
  if (km > 1e-20) { float f = inversesqrt(km); n = normalize(tg * f * rr.x + bt * f * rr.y + n * sqrt(max(0.05, 1.0 - dot(rr, rr)))); }
  // optiques
  if (COUCHE(7)) { c *= mix(1.0, 0.25, casse); lum += vec3(1.25, 1.15, 0.90) * phares * (1.0 - casse) * (1.0 - brule); } if (COUCHE(8)) { lum += vec3(0.85, 0.05, 0.03) * (0.35 * phares + 0.9 * frein + 0.9 * eclat) * (1.0 - casse) * (1.0 - brule); } if (COUCHE(9)) lum += vec3(0.95, 0.42, 0.04) * (phares * 0.12 + cligno) * (1.0 - brule) * (1.0 - casse); if (allume > 0.5) lum += pow(c, vec3_splat(0.6)) * 1.1; if (COUCHE(17) || COUCHE(29) || COUCHE(31)) lum += c * phares * vec3(0.55, 0.75, 0.40) * 1.4;
  // éclairement : comme le reste de la scène (diffuse dans l'espace de l'écran), reflets de Cook-Torrance, vernis par-dessus
  vec3 v = vue / max(dist, 1e-4), s = normalize(u_soleil.xyz), h = normalize(s + v), l = reflect(-v, n), ll = reflect(-v, lisse); float jour = ombre(v_monde, dot(lisse, s) < 0.0 ? g : lisse), nl = max(dot(n, s), 0.0) * jour, nv = max(dot(n, v), 0.02), nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0); vec3 loc = lueurs(v_monde, n), f0 = mix(vec3_splat(0.04), c, metal); rug = clamp(rug, 0.05, 1.0);
  if (u_arme.x > 0.5) {   // vitre : reflet, teinte, poussière, éclats
    float Fv0 = 0.16 * Ve.y * Ve.y, F = Fv0 + (1.0 - Fv0) * pow(1.0 - nv, 5.0), pous = clamp(cr2 * 1.1 + (sal * 0.10 + Ve.z * 0.25) * (0.5 + u2.z) + u.x * 0.05 * age, 0.0, 0.92); if (fele > 0.5) { vec2 q = al.x > al.z ? P.zy : P.xy; float f = 0.0; for (int i = 0; i < 2; ++i) { vec2 o = q * (i == 0 ? 2.3 : 5.1), g = fract(o + 0.5) - 0.5 + 0.18 * sin(floor(o + 0.5) * 7.0); float a = atan2(g.y, g.x), d = length(g); f = max(f, (1.0 - smoothstep(0.0, 0.05 + 0.02 * d, abs(sin(a * 5.5 + 0.6 * sin(d * 19.0))) * d)) * (1.0 - smoothstep(0.30, 0.5, d))); } pous = max(pous, f * 0.85); } vec3 ref = autour(ll, Ve.x) * F + u_couleurSoleil.xyz * min(ggx(max(dot(lisse, h), 0.0), max(dot(lisse, s), 0.02), nv, max(Ve.x, 0.07)) * F * 3.0, 3.0) + loc * F;
    vec3 terreV = pow(c, vec3_splat(1.0 / 2.2)) * (u_couleurSoleil.xyz * nl + mix(u_sol.xyz, u_ciel.xyz, n.y * 0.5 + 0.5) + loc); float a = clamp(F + 0.22 + pous * 0.8, 0.0, 1.0); gl_FragColor = vec4(mix(ref + terreV * pous * 0.8 + vec3(0.010, 0.016, 0.014), u_brouillard.xyz * a, brume), a); return; }
  float dedans = couche > 24.5 || COUCHE(20) || COUCHE(12) || COUCHE(11) || COUCHE(10) || COUCHE(17) ? mix(0.55, 1.0, occ) : 1.0;
  vec3 dif = pow(c * (1.0 - metal), vec3_splat(1.0 / 2.2)) * (u_couleurSoleil.xyz * nl * mix(0.35, 1.0, smoothstep(0.15, 0.6, occ)) * dedans + (mix(u_sol.xyz, u_ciel.xyz, n.y * 0.5 + 0.5) + u_couleurSoleil.xyz * 0.16 * (1.0 - jour)) * occ + loc);   // à l'ombre, le soleil arrive encore par rebonds : sol clair, vitres, habitacle
  vec4 e = rug * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04); float e4 = min(e.x * e.x, exp2(-9.28 * nv)) * e.x + e.y; vec2 ab = vec2(-1.04, 1.04) * e4 + e.zw; vec3 F1 = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
  vec3 spec = autour(l, rug) * pow(max(f0 * ab.x + ab.y, vec3_splat(0.0)), vec3_splat(0.6)) * mix(1.0, occ, 0.85) * (metal > 0.5 ? 1.0 : 0.75) + u_couleurSoleil.xyz * min(F1 * ggx(nh, nl, nv, rug) * nl * 3.14159, vec3_splat(2.5)) * mix(0.3, 1.0, occ) + f0 * loc * (1.0 - rug) * 1.5;
  if (vernis > 0.01) { float nvl = max(dot(lisse, v), 0.02), Fc = 0.16 * Pe.z * Pe.z, Fv = (Fc + (1.0 - Fc) * pow(1.0 - nvl, 5.0)) * vernis; dif *= 1.0 - Fv; spec += autour(ll, Pe.y) * Fv * mix(0.35, 1.0, occ) + u_couleurSoleil.xyz * min(ggx(max(dot(lisse, h), 0.0), max(dot(lisse, s), 0.02), nvl, max(Pe.y, 0.07)) * Fv * 2.2, 2.2) * jour * smoothstep(0.2, 0.6, occ); }
  vec3 mat = dif + min(spec, vec3_splat(0.35)); float mx = max(mat.x, max(mat.y, mat.z)); if (mx > 0.55) mat *= (0.55 + 0.33 * (1.0 - exp((0.55 - mx) / 0.60))) / mx;   // une tôle blanche en plein soleil garde ses reliefs ; seuls reflets vifs et lampes saturent
  gl_FragColor = vec4(mix(mat + max(spec - 0.35, vec3_splat(0.0)) * 0.6 + lum, u_brouillard.xyz, brume), 1.0 / max(dist, 0.1));
}
