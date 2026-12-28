cmake_minimum_required(VERSION 3.25)
if(NOT DEFINED WORK_DIR OR WORK_DIR STREQUAL "")
  message(FATAL_ERROR "provide a dedicated WORK_DIR")
endif()
set(checker "${CMAKE_CURRENT_LIST_DIR}/../check_layering.cmake")
function(probe name source header spelling expected)
  set(root "${WORK_DIR}/${name}/src")
  foreach(rel IN ITEMS "${source}" "${header}")
    get_filename_component(dir "${root}/${rel}" DIRECTORY)
    file(MAKE_DIRECTORY "${dir}")
  endforeach()
  file(WRITE "${root}/${header}" "#pragma once\n")
  file(WRITE "${root}/${source}" "#include \"${spelling}\"\n")
  execute_process(COMMAND "${CMAKE_COMMAND}" "-DSRC_ROOT=${root}" -P "${checker}"
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  string(FIND "${out}${err}" "${expected}" pos)
  if(expected STREQUAL "OK: layering contract holds")
    if(NOT rc EQUAL 0 OR pos EQUAL -1)
      message(SEND_ERROR "${name}: expected acceptance; got ${rc}: ${out}${err}")
    endif()
  elseif(rc EQUAL 0 OR pos EQUAL -1)
    message(SEND_ERROR "${name}: expected ${expected}; got ${rc}: ${out}${err}")
  endif()
endfunction()
probe(desktop_to_server core/probe.cpp dnsserver/dns/dns.hpp
      dnsserver/dns/dns.hpp "desktop cannot include server")
probe(server_to_desktop dnsserver/app/probe.cpp core/wire/DnsMessage.h
      core/wire/DnsMessage.h "server cannot include desktop")
probe(desktop_ok core/probe.cpp core/wire/DnsMessage.h
      core/wire/DnsMessage.h "OK: layering contract holds")
probe(local_area dnsserver/core/probe.cpp dnsserver/core/service/ctlsvc.hpp
      service/ctlsvc.hpp "OK: layering contract holds")
probe(local_leaf dnsserver/app/probe.cpp dnsserver/dns/dns.hpp
      dns/dns.hpp "OK: layering contract holds")
probe(escaped dnsserver/app/probe.cpp dnsserver/core/json.hpp
      ../core/json.hpp "invalid server include")
probe(missing dnsserver/app/probe.cpp dnsserver/core/json.hpp
      config/missing.hpp "unresolved server include")
probe(old_location dnsserver/app/probe.cpp config/schema.hpp
      config/schema.hpp "unresolved server include")
file(MAKE_DIRECTORY "${WORK_DIR}/collision/src/dnsserver/core/dns")
file(WRITE "${WORK_DIR}/collision/src/dnsserver/core/dns/dns.hpp" "#pragma once\n")
probe(collision dnsserver/app/probe.cpp dnsserver/dns/dns.hpp
      dns/dns.hpp "ambiguous server include")
