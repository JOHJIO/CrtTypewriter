#version 120

void main() {
    // 传递纹理坐标到片段着色器
    gl_TexCoord[0] = gl_MultiTexCoord0;
    // 裁剪空间坐标
    gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;
}