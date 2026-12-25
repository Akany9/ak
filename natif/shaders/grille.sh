// Terrain d'essai gradué : gris, traits tous les 1, 5 et 10 m, cotes peintes en mètres. u_mode.y : 1 si le scénario le demande ; u_mode.z : altitude du zéro. Aucune texture.
uniform vec4 u_monde;
float trait(float p, float pas, float demi) { float f = max(fwidth(p), 1e-5); float d = abs(fract(p / pas - 0.5) - 0.5) * pas; return (1.0 - smoothstep(demi, demi + f * 1.3, d)) * (1.0 - smoothstep(0.18, 0.45, f / pas)); }
float barre(vec2 q, vec2 c, vec2 h) { vec2 d = abs(q - c) - h; return step(max(d.x, d.y), 0.0); }
float bit(float m, float k) { return mod(floor(m / k), 2.0); }
float chiffre(vec2 q, float n) {   // sept segments, dans 0 à 0,5 par 0 à 1
  float m = n < 0.0 ? 64.0 : n < 0.5 ? 63.0 : n < 1.5 ? 6.0 : n < 2.5 ? 91.0 : n < 3.5 ? 79.0 : n < 4.5 ? 102.0 : n < 5.5 ? 109.0 : n < 6.5 ? 125.0 : n < 7.5 ? 7.0 : n < 8.5 ? 127.0 : 111.0;
  float a = bit(m, 1.0) * barre(q, vec2(0.25, 0.94), vec2(0.25, 0.06)) + bit(m, 2.0) * barre(q, vec2(0.44, 0.75), vec2(0.06, 0.25)) + bit(m, 4.0) * barre(q, vec2(0.44, 0.25), vec2(0.06, 0.25)) + bit(m, 8.0) * barre(q, vec2(0.25, 0.06), vec2(0.25, 0.06));
  return min(1.0, a + bit(m, 16.0) * barre(q, vec2(0.06, 0.25), vec2(0.06, 0.25)) + bit(m, 32.0) * barre(q, vec2(0.06, 0.75), vec2(0.06, 0.25)) + bit(m, 64.0) * barre(q, vec2(0.25, 0.5), vec2(0.25, 0.06)));
}
float nombre(vec2 q, float v) {   // signe puis trois chiffres, 1 de haut, 0,7 par signe
  if (q.x < 0.0 || q.x > 2.8 || q.y < 0.0 || q.y > 1.0) return 0.0;
  float k = floor(q.x / 0.7), a = abs(v); vec2 c = vec2(q.x - k * 0.7, q.y);
  if (k < 0.5) return v < 0.0 ? chiffre(c, -1.0) : 0.0;
  if (k < 1.5) return a > 99.5 ? chiffre(c, floor(a / 100.0 + 0.001)) : 0.0;
  if (k < 2.5) return a > 9.5 ? chiffre(c, mod(floor(a / 10.0 + 0.01), 10.0)) : 0.0;
  return chiffre(c, mod(floor(a + 0.1), 10.0));
}
vec3 grilleSol(vec3 monde, float route) {
  vec2 p = vec2(-(monde.x + u_monde.y), monde.z + u_monde.z);   // x vers la gauche : les cotes se lisent en regardant vers +z
  vec2 k = floor(p / 10.0 + 0.5), q = p - k * 10.0; vec2 dalle = floor(p / 10.0);
  vec3 c = vec3_splat(mix(0.40, 0.45, mod(dalle.x + dalle.y, 2.0))) * mix(1.0, 0.62, route);
  c = mix(c, vec3_splat(0.27), 0.55 * max(trait(p.x, 1.0, 0.012), trait(p.y, 1.0, 0.012)));
  c = mix(c, vec3_splat(0.18), 0.8 * max(trait(p.x, 5.0, 0.025), trait(p.y, 5.0, 0.025)));
  c = mix(c, vec3_splat(0.92), max(trait(p.x, 10.0, 0.05), trait(p.y, 10.0, 0.05)));
  if (abs(p.x) < 5.0) c = mix(c, vec3(0.80, 0.16, 0.12), trait(p.x, 10.0, 0.10)); if (abs(p.y) < 5.0) c = mix(c, vec3(0.14, 0.32, 0.85), trait(p.y, 10.0, 0.10));   // axes : x = 0 rouge, z = 0 bleu
  float t = nombre((q - vec2(0.15, 1.15)) / 0.8, -k.x * 10.0), u = nombre((q - vec2(0.15, 0.2)) / 0.8, k.y * 10.0), loin = 1.0 - smoothstep(0.12, 0.35, max(fwidth(p.x), fwidth(p.y)));
  c = mix(c, vec3(0.95, 0.45, 0.38), t * loin); c = mix(c, vec3(0.50, 0.68, 1.0), u * loin); return c;   // cote x en rouge, cote z en bleu
}
vec3 grilleMur(vec3 monde, vec3 n, vec3 teinte) {
  vec3 m = vec3(monde.x + u_monde.y, monde.y - u_mode.z, monde.z + u_monde.z), c = mix(vec3_splat(0.72), teinte, 0.25);
  if (abs(n.y) > 0.7) { vec2 p = vec2(-m.x, m.z); return mix(c * 0.92, vec3_splat(0.25), 0.6 * max(trait(p.x, 1.0, 0.012), trait(p.y, 1.0, 0.012))); }
  float cap = floor(atan2(n.x, n.z) * 57.29578 + 0.5) * 0.01745329; vec2 r = vec2(cos(cap), -sin(cap));   // au degré près : la normale tirée des dérivées tremble, et loin de l'origine un rien décale les traits
  float s = dot(m.xz, r), h = m.y;                    // vers la droite de qui regarde le mur
  c = mix(c, vec3_splat(0.32), 0.45 * trait(h, 0.5, 0.006)); c = mix(c, vec3_splat(0.22), 0.75 * max(trait(h, 1.0, 0.012), trait(s, 1.0, 0.008)));
  c = mix(c, vec3(0.90, 0.55, 0.10), trait(h, 5.0, 0.03));
  float k = floor(h + 0.5), l = floor(s / 4.0); vec2 q = vec2(s - l * 4.0 - 0.1, h - k - 0.03) / 0.42; float loin = 1.0 - smoothstep(0.012, 0.035, max(fwidth(s), fwidth(h)));
  return k > 0.5 ? mix(c, vec3(0.75, 0.10, 0.05), nombre(q, k) * loin) : c;                 // hauteur en mètres, tous les 4 m le long du mur
}
