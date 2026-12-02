# model/: the document (plan §4.1). Includes base and core only.
app_module(model SOURCES Model.cpp EnvTime.cpp DEPS deck::base app::core)
