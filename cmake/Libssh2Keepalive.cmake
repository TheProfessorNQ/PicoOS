# Reproducible narrow patch to the locked upstream source. Never edit .deps.
# Keep nonblocking keepalive payload identity stable and propagate EAGAIN so
# the caller can finish it before starting a competing channel/rekey operation.
function(picoos_libssh2_keepalive source_root output_variable)
    set(input "${source_root}/src/keepalive.c")
    file(SHA256 "${input}" original_hash)
    if(NOT original_hash STREQUAL "5480c6917f7af272bbc4efa23fb52f97a72aa4602a33398945bb6c4fc5e8df2c")
        message(FATAL_ERROR "libssh2 keepalive source changed: review the nonblocking patch")
    endif()
    file(READ "${input}" source)
    string(REPLACE [=[        unsigned char keepalive_data[] =
            "\x50\x00\x00\x00\x15keepalive@libssh2.orgW";
        size_t len = sizeof(keepalive_data) - 1;
        int rc;

        keepalive_data[len - 1] = (unsigned char)session->keepalive_want_reply;]=]
    [=[        /* PicoOS: retries need the same persistent packet identity. */
        static const unsigned char no_reply[] =
            "\x50\x00\x00\x00\x15keepalive@libssh2.org\x00";
        static const unsigned char with_reply[] =
            "\x50\x00\x00\x00\x15keepalive@libssh2.org\x01";
        const unsigned char *keepalive_data = session->keepalive_want_reply ?
            with_reply : no_reply;
        size_t len = sizeof(no_reply) - 1;
        int rc;

        /* A different partially sent packet or an in-progress KEX must be
           resumed by its owner. Skip this optional keepalive without claiming
           it was sent. Only return EAGAIN when our own payload needs retry. */
        if((session->packet.olen &&
            session->packet.odata != keepalive_data) ||
           ((session->state & SSH2_STATE_EXCHANGING_KEYS) &&
            (!session->packet.olen ||
             session->packet.odata != keepalive_data))) {
            if(seconds_to_next)
                *seconds_to_next = 0;
            return LIBSSH2_ERROR_NONE;
        }]=] source "${source}")
    string(REPLACE [=[        /* Silently ignore PACKET_EAGAIN here: if the write buffer is
           already full, sending another keepalive is not useful. */
        if(rc && rc != LIBSSH2_ERROR_EAGAIN) {]=]
    [=[        /* PicoOS: an incomplete send owns the transport packet. Do not
           mark it sent or wait another interval before the caller retries. */
        if(rc == LIBSSH2_ERROR_EAGAIN) {
            if(seconds_to_next)
                *seconds_to_next = 0;
            return rc;
        }
        if(rc) {]=] source "${source}")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/libssh2-patched/keepalive.c")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/libssh2-patched")
    file(CONFIGURE OUTPUT "${output}" CONTENT "${source}" @ONLY NEWLINE_STYLE UNIX)
    set(${output_variable} "${output}" PARENT_SCOPE)
endfunction()
