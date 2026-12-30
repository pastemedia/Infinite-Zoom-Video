#pragma once
#include "core/studio.h"
#include <QOpenGLFunctions>
#include <QtOpenGL/QOpenGLFramebufferObject>
#include <QtOpenGL/QOpenGLPaintDevice>
#include <QtOpenGL/QOpenGLShaderProgram>
namespace oz {
// Alternate two accumulation textures. Only the finished stack crosses the GPU boundary.
class GLStack {
    QOpenGLShaderProgram program;
    using Fbo = QOpenGLFramebufferObject;
    std::unique_ptr<Fbo> source, a, b;

  public:
    QImage render(QSize size, const QList<QPointF> &radii, const Renderer::PaintPlane &paint) {
        if (!program.isLinked()) {
            check(program.addShaderFromSourceCode(QOpenGLShader::Vertex, R"(
 attribute vec2 coords;
 varying vec2 uv;
 void main(){uv=coords*.5+.5;gl_Position=vec4(coords,0.,1.);}
 )") && program.addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
 #ifdef GL_ES
 precision highp float;
 #endif
 varying vec2 uv;
 uniform sampler2D bottom;
 uniform vec2 radius; uniform vec2 pixel;
 uniform sampler2D topLayer;
 vec3 linearize(vec3 x){return mix(x/12.92,pow((x+.055)/1.055,vec3(2.4)),step(.04045,x));}
 void main(){
 vec4 p=texture2D(topLayer,uv);
 if(radius.y>=1.){
 float n=1.;
 for(int y=-5;y<=5;y++)for(int x=-8;x<=8;x++){
 vec2 q=vec2(float(x),float(y));
 vec2 d=q/radius;
 if((x!=0||y!=0)&&dot(d,d)<=1.000001){
 p+=texture2D(topLayer,clamp(uv+pixel*q,pixel*.5,vec2(1.)-pixel*.5));n+=1.;
 }
 }
 p/=n;
 }
 vec3 c=mix(linearize(texture2D(bottom,uv).rgb),linearize(clamp(p.rgb/max(p.a,.00001),0.,1.)),p.a);
 gl_FragColor=vec4(mix(c*12.92,1.055*pow(c,vec3(1./2.4))-.055,step(.0031308,c)),1.);
 }
 )") && program.link(),
                  "Cannot link layer shader");
        }
        if (!source || source->size() != size) {
            source = std::make_unique<Fbo>(size, Fbo::CombinedDepthStencil);
            a = std::make_unique<Fbo>(size);
            b = std::make_unique<Fbo>(size);
        }
        auto gl = QOpenGLContext::currentContext()->functions();
        check(a->bind(), "Layer texture unavailable");
        gl->glDisable(GL_SCISSOR_TEST);
        gl->glClearColor(16 / 255.f, 20 / 255.f, 26 / 255.f, 1);
        gl->glClear(GL_COLOR_BUFFER_BIT);
        for (int i = -1; i + 1 < radii.size(); i++) {
            check(source->bind(), "Cannot bind layer");
            gl->glClearColor(0, 0, 0, 0);
            gl->glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
            {
                QOpenGLPaintDevice device(size);
                QPainter p(&device);
                check(p.isActive(), "Cannot draw plane");
                paint(p, i);
            }
            check(b->bind() && program.bind(), "Cannot blend overlay");
            gl->glViewport(0, 0, size.width(), size.height());
            for (auto mode : {GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_DEPTH_TEST, GL_BLEND})
                gl->glDisable(mode);
            gl->glActiveTexture(GL_TEXTURE1);
            gl->glBindTexture(GL_TEXTURE_2D, source->texture());
            gl->glActiveTexture(GL_TEXTURE0);
            gl->glBindTexture(GL_TEXTURE_2D, a->texture());
            program.setUniformValue("pixel", QVector2D(1.f / size.width(), 1.f / size.height()));
            program.setUniformValue("radius", QVector2D(radii.at(i + 1)));
            program.setUniformValue("bottom", 0);
            program.setUniformValue("topLayer", 1);
            const GLfloat corners[] = {-1, -1, 1, -1, -1, 1, 1, 1};
            gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
            program.enableAttributeArray("coords");
            program.setAttributeArray("coords", corners, 2);
            gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            program.disableAttributeArray("coords");
            program.release();
            a.swap(b);
        }
        auto image = a->toImage();
        a->release();
        return image.convertToFormat(QImage::Format_RGB32);
    }
};
} // namespace oz
