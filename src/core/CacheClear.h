#pragma once
template <class Local, class System>
bool clearAfterChange(Local local, System system) {
    local();
    return system();
}
