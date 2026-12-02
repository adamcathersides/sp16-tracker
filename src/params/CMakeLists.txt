# params/: the parameter catalogue (plan §4.2), bound to the model at compile time. Includes base and model.
app_module(params SOURCES Params.cpp DEPS deck::base app::model)
