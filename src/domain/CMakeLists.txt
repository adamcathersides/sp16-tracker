# domain/: the application's behaviour over the model (plan §3): the one model → engine forwarder (EngineSync), and the
# controllers the GUI and the surface call (Performer: the physical UI's engine-facing actions). Includes every module
# of layers 0–4 except platform.
app_module(domain SOURCES EngineSync.cpp Performer.cpp Recorder.cpp VelocityCurve.cpp
           DEPS app::base app::model app::params app::edit app::engine)
