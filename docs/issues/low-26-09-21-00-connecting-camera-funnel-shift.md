# Bird's-eye camera shifts the world 176 px left while connecting

Area: render-3d
Where: render::k_funnel_dialog_reserved_width_px, view_cameras.cpp, renderer.cpp

In `k_connecting` the bird's-eye camera still shifts the world 176 px left for the funnel column although no funnel is drawn. Skip the reservation while connecting.
