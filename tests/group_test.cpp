#include "../common/group.h"
#include <cassert>

// Fail safely if the group guard ever tries to signal a forbidden target.
extern "C" int __wrap_killpg(int, int)
{
    std::abort();
}

int main()
{
    pipeline::Shared page{};
    pipeline::shared=&page;
    std::vector<pid_t> children(3,getpid());
    for (pid_t id : {-1,0,1,getpgrp(),getpgrp()+100000}) {
        pipeline::Group group;
        group.id=id;
        assert(!pipeline::owned(id,children));
        assert(!group.pause(children));
        group.paused=true;
        assert(!group.resume(children));
    }
    std::cout << "PASS invalid, unowned and caller process groups rejected before killpg\n";
}
