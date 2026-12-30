file(GLOB programs RELATIVE ${FROM} ${FROM}/*.exe ${FROM}/*.dll)

foreach(program IN LISTS programs)
    if(EXISTS ${TO}/${program})
        file(TIMESTAMP ${FROM}/${program} new_time)
        file(TIMESTAMP ${TO}/${program} old_time)

        if(NOT new_time STREQUAL old_time)
            file(APPEND ${TO}/${program} "")
        endif()
    endif()
endforeach()

file(COPY ${FROM}/ DESTINATION ${TO} PATTERN "*.ilk" EXCLUDE)
