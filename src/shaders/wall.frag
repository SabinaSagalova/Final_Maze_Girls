#version 330 core
out vec4 FragColor;
in VS_OUT {
    vec3 FragPos;
    vec2 TexCoords;
    mat3 TBN;
} fs_in;

uniform sampler2D albedoMap;
uniform sampler2D displacementMap;
uniform vec3 viewPos;
uniform vec3 lightPos;
uniform float heightScale;
uniform float emissivePower; // new: emissive strength
uniform float rimPower;      // new: rim/fresnel power

// Parallax Mapping (same as before)
vec2 ParallaxMapping(vec2 texCoords, vec3 viewDir)
{
    const float minLayers = 8;
    const float maxLayers = 32;
    float numLayers = mix(maxLayers, minLayers, abs(dot(vec3(0.0,0.0,1.0), viewDir)));
    float layerDepth = 1.0 / numLayers;
    float currentLayerDepth = 0.0;
    vec2 P = viewDir.xy * heightScale;
    vec2 deltaTex = P / numLayers;
    vec2 currentTex = texCoords;
    float currentDepthMapValue = texture(displacementMap, currentTex).r;

    for(int i=0;i<100;i++){
        if(currentLayerDepth >= currentDepthMapValue) break;
        currentTex -= deltaTex;
        currentDepthMapValue = texture(displacementMap, currentTex).r;
        currentLayerDepth += layerDepth;
    }

    vec2 prevTex = currentTex + deltaTex;
    float afterDepth  = currentDepthMapValue - currentLayerDepth;
    float beforeDepth = texture(displacementMap, prevTex).r - (currentLayerDepth - layerDepth);
    float weight = clamp(afterDepth / (afterDepth - beforeDepth + 1e-6), 0.0, 1.0);
    vec2 finalTex = mix(prevTex, currentTex, weight);
    return finalTex;
}

void main()
{
    // viewDir in tangent space
    vec3 viewDirT = normalize(fs_in.TBN * (viewPos - fs_in.FragPos));
    vec2 tc = fs_in.TexCoords;

    vec2 displacedTexCoords = ParallaxMapping(tc, viewDirT);
    vec3 albedo = texture(albedoMap, displacedTexCoords).rgb;
    float height = texture(displacementMap, displacedTexCoords).r;

    // Stylized normal: reinterpret displacement rgb as fake normals (gives painterly relief)
    vec3 normal = texture(displacementMap, displacedTexCoords).rgb;
    normal = normalize(normal * 2.0 - 1.0);
    normal = normalize(fs_in.TBN * normal);

    vec3 lightDir = normalize(lightPos - fs_in.FragPos);
    vec3 V = normalize(viewPos - fs_in.FragPos);
    vec3 H = normalize(lightDir + V);

    float diff = max(dot(normal, lightDir), 0.0);
    float spec = pow(max(dot(normal, H), 0.0), 48.0);

    // Pastel / neon base tint
    vec3 baseTint = vec3(1.0, 0.45, 0.92); // magenta-pink base
    // Blend with albedo for soft pastel tones
    vec3 baseColor = mix(baseTint, albedo, 0.6);

    // Ambient + diffuse
    vec3 ambient = 0.08 * baseColor;
    vec3 diffuse = 0.9 * diff * baseColor;

    // Specular colored slightly magenta
    vec3 specular = 1.2 * spec * vec3(1.0, 0.7, 1.0);

    // Fresnel/Rim glow (adds neon outline at grazing angles)
    float rim = pow(1.0 - max(dot(normal, V), 0.0), rimPower);
    vec3 rimColor = vec3(1.0, 0.2, 0.9) * rim * 0.9; // bright magenta rim

    // Emissive layer (bright patches that simulate bloom when very bright)
    // Emissive uses height + spec to create hotspots
    float emissiveMask = smoothstep(0.35, 0.8, height) * (0.5 + spec*2.0);
    vec3 emissive = vec3(1.0, 0.3, 0.95) * emissiveMask * emissivePower;

    // Combine
    vec3 color = ambient + diffuse + specular + rimColor + emissive;

    // Slight tone mapping / contrast
    color = color / (color + vec3(1.0));
    // subtle gamma
    color = pow(color, vec3(1.0/1.0));

    // distance-based soft fade to deepen 'pastel neon' mood
    float d = length(viewPos - fs_in.FragPos);
    color *= 1.0 - clamp(d * 0.01, 0.0, 0.45);

    FragColor = vec4(color, 1.0);
}
