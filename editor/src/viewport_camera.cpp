#include "viewport_camera.hpp"

namespace vlx::editor
{
    ViewportCamera::ViewportCamera(EditorCamera& editorCamera) : m_editorCamera(editorCamera), m_camera(editorCamera.getCamera())
    {

    }

    void ViewportCamera::update(engine::Entity gameCamera, bool playing)
    {
        engine::Camera& editorCamera = m_editorCamera.getCamera();
        m_cut = gameCamera != m_gameCamera;

        if(!playing && m_beforePlay)
        {
            copyView(*m_beforePlay, editorCamera);
            m_editorCamera.cancelFocus();
            m_beforePlay.reset();
            m_cut = true;
        }
        else if(playing && m_cut && !gameCamera.isValid())
        {
            if(!m_beforePlay)
                m_beforePlay = editorCamera;

            copyView(m_camera, editorCamera);
            m_editorCamera.cancelFocus();
        }

        m_gameCamera = gameCamera;
        m_camera = editorCamera;

        if(gameCamera.isValid())
            m_camera.lookThrough(gameCamera);
    }

    const engine::Camera& ViewportCamera::getCamera() const
    {
        return m_camera;
    }

    bool ViewportCamera::hasCut() const
    {
        return m_cut;
    }

    void ViewportCamera::copyView(const engine::Camera& from, engine::Camera& to)
    {
        to.setPosition(from.getPosition());
        to.setYaw(from.getYaw());
        to.setPitch(from.getPitch());
    }
} //namespace vlx::editor
