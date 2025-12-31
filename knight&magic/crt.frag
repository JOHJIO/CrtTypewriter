#version 120

uniform sampler2D tex;
uniform float time;
uniform vec2 resolution;

uniform float scanIntensity; 
uniform float curveVal;      

// Ó³ÉäÇòÃæ
vec2 curve(vec2 uv) {
    uv = (uv - 0.5) * 2.0;
    vec2 offset = abs(uv.yx) / vec2(max(curveVal, 1.0), max(curveVal, 1.0)); 
    uv = uv + uv * offset * offset;
    uv = uv * 0.92; 
    uv = (uv / 2.0) + 0.5;
    return uv;
}

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec2 crtUV = curve(uv);

    // ±ßÔµÌÞ³ý
    if (crtUV.x < 0.0 || crtUV.x > 1.0 || crtUV.y < 0.0 || crtUV.y > 1.0) {
        gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    // É«É¢
    float dist = distance(crtUV, vec2(0.5));
    float aber = 0.005 + dist * 0.01;
    
    float r = texture2D(tex, crtUV + vec2(aber, 0.0)).r;
    float g = texture2D(tex, crtUV).g;
    float b = texture2D(tex, crtUV - vec2(aber, 0.0)).b;

    vec4 baseColor = vec4(r, g, b, 1.0);

    // ¸ßË¹Ä£ºý
    vec4 blurColor = vec4(0.0);
    float blurSize = 0.003;//0.003
    blurColor += texture2D(tex, crtUV + vec2(-blurSize, -blurSize));
    blurColor += texture2D(tex, crtUV + vec2(blurSize,  blurSize));
    blurColor += texture2D(tex, crtUV + vec2(-blurSize, blurSize));
    blurColor += texture2D(tex, crtUV + vec2(blurSize,  -blurSize));
    
    vec4 finalColor = mix(baseColor, blurColor, 0.3);

    // É¨ÃèÏß
    float scanline = sin(crtUV.y * 800.0 + time * 5.0) * scanIntensity;
    finalColor.rgb -= scanline;

    // °µ½Ç
    float vignette = smoothstep(0.65, 0.35, dist);
    finalColor.rgb *= vignette;

    finalColor.rgb *= 1.2;

    gl_FragColor = finalColor;
}