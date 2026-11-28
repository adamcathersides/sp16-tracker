# domain/: the application's behaviour over the model (plan §3): the one model → engine forwarder (EngineSync), and the
# controllers the GUI and the surface call. Includes every module of layers 0–4 except platform.
app_module(domain SOURCES EngineSync.cpp PowerPolicy.cpp Arrangement.cpp SceneOps.cpp FrameOps.cpp Projects.cpp
           Render.cpp
           DEPS app::base app::model app::params app::edit app::engine app::services)
