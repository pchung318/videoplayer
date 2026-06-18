/* ***** BEGIN LICENSE BLOCK *****
 *
 * The MIT License
 *
 * Copyright (c) 2008 BBC Research
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * ***** END LICENSE BLOCK ***** */

#include <QtGui>
#include <QOpenGLContext>
#include <QTimer>

#include "GLvideo_mt.h"
#include "GLvideo_rt.h"
#include "videoTransport.h"

#include "GLvideo_rtAdaptor.h"
#ifdef Q_WS_X11
# define RTADAPTOR(obj) mkGLvideo_rtAdaptorQTX11(obj)
#else
# define RTADAPTOR(obj) mkGLvideo_rtAdaptorQT(obj)
#endif

GLvideo_mt::GLvideo_mt(QWidget* parent, VideoTransport *v, GLvideo_params& vr_params, GLfrontend_old* frontend)
: QGLWidget(parent)
, renderThread(new GLvideo_rt(RTADAPTOR(*this), v, vr_params, frontend))
, vr_params(vr_params)
, done_qt_glinit(0)
, render_thread_started(0)
, render_timer(NULL)
{
	setMouseTracking(true);
}

GLvideo_mt::~GLvideo_mt()
{
	if (render_timer) {
		render_timer->stop();
	}
	if(renderThread) delete renderThread;
}

#include <iostream>
void GLvideo_mt::initializeGL()
{
	/* initializeGL is called by QT from QGLWidget::glInit. */
	done_qt_glinit = 1;
	/* All GL commands are handled by the rendering thread.  Defer the
	 * handoff until Qt's own resize/paint event that called initializeGL()
	 * has returned, otherwise Qt5 may try to make the moved context current
	 * again on the GUI thread during fullscreen setup. */
	doneCurrent();
	QTimer::singleShot(0, this, SLOT(startRenderThread()));
}

void GLvideo_mt::startRenderThread()
{
	if (render_thread_started) {
		return;
	}
	render_thread_started = 1;
#ifdef Q_OS_MAC
	renderThread->init();
	render_timer = new QTimer(this);
	connect(render_timer, SIGNAL(timeout()), this, SLOT(renderFrame()));
	render_timer->start(0);
#else
#if QT_VERSION >= QT_VERSION_CHECK(5, 0, 0)
	if (context() && context()->contextHandle())
		context()->contextHandle()->moveToThread(renderThread);
#endif
	renderThread->start(/*QThread::TimeCriticalPriority*/);
#endif
}

void GLvideo_mt::renderFrame()
{
	renderThread->renderFrame();
}

void GLvideo_mt::paintGL()
{
	/* All GL commands are handled by the rendering thread */
}

void GLvideo_mt::resizeGL(int w, int h)
{
	/* Signal the resize to the rendering thread, but don't issue
	 * any GL commands in this context */
	renderThread->resizeViewport(w, h);
}

void GLvideo_mt::paintEvent(QPaintEvent * event)
{
	/* Painting is handled by the worker thread, however, QT internally
	 * initializes the GL context and state by QGLWidget::glInit() if
	 * uninitialized during handling paintEvent.
	 * If no initialization has occured, pass the call to the parent.
	 * However, all subsequent calls must be absorbed, since QT's
	 * default paintEvent handler will call makeCurrent() and play
	 * havock with the rendering context */
	if (!done_qt_glinit)
		QGLWidget::paintEvent(event);
}

void GLvideo_mt::resizeEvent(QResizeEvent * event)
{
	/* Painting is handled by the worker thread, however, QT internally
	 * initializes the GL context and state by QGLWidget::glInit() if
	 * uninitialized during handling resizeEvent.
	 * If no initialization has occured, pass the call to the parent.
	 * However, all subsequent calls must be absorbed, since QT's
	 * default resizeEvent handler will call makeCurrent() and play
	 * havock with the rendering context */
#ifdef Q_OS_MAC
	/* On macOS the QGLWidget context is kept on the GUI thread, so Qt must
	 * see resize events to update the NSOpenGL drawable after live window
	 * resizes.  Skipping the base handler leaves new frames painted into the
	 * lower-left portion of the resized window. */
	QGLWidget::resizeEvent(event);
#else
	if (!done_qt_glinit)
		QGLWidget::resizeEvent(event);
	else
		resizeGL(event->size().width(), event->size().height());
#endif
}
