#include "libTest.h"

static Buffer *caf_test_response(SimECUGenerator *generator, final Buffer *binRequest) {
    (void)generator;
    if (binRequest->size == 2 &&
        binRequest->buffer[0] == OBD_SERVICE_SHOW_CURRENT_DATA &&
        binRequest->buffer[1] == 0x0C) {
        return ad_buffer_from_ascii_hex("410C1AF8");
    }
    return ad_buffer_new();
}

static void ensureCanAutoFormattingIsHonoured() {
    SimELM327 *elm327 = tf_sim_elm327_new();
    LIST_SIM_ECU(elm327->ecus)->list[0]->generator->response = caf_test_response;
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);

    final VehicleIFace *iface = tf_ad_serial_open(strdup(elm327->device_location));
    final Serial *serial = (Serial *)iface->device;
    iface->lock(iface);

    iface->device->send(iface->device, "ate0");
    iface->device->recv(iface->device);
    iface->device->send(iface->device, "atsp6");
    iface->device->recv(iface->device);
    iface->device->send(iface->device, "ath0");
    iface->device->recv(iface->device);
    iface->device->send(iface->device, "ats1");
    iface->device->recv(iface->device);
    iface->device->send(iface->device, "atcaf0");
    iface->device->recv(iface->device);

    viface_clear_data(iface);
    iface->device->send(iface->device, "010C");
    viface_clear_data(iface);
    iface->device->recv(iface->device);
    assert(strstr(serial->recv_buffer->buffer, "NO DATA") != null);

    viface_clear_data(iface);
    iface->device->send(iface->device, "02010C");
    viface_clear_data(iface);
    iface->device->recv(iface->device);
    assert(strstr(serial->recv_buffer->buffer, "04 41 0C 1A F8") != null);

    iface->device->send(iface->device, "atcaf1");
    iface->device->recv(iface->device);
    viface_clear_data(iface);
    iface->device->send(iface->device, "010C");
    viface_clear_data(iface);
    iface->device->recv(iface->device);
    assert(strstr(serial->recv_buffer->buffer, "41 0C 1A F8") != null);

    iface->unlock(iface);
}

void testAutomaticMode() {
    SimELM327* elm327 = tf_sim_elm327_new();
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    iface->lock(iface);
    iface->device->send(iface->device, gprintf("atsp %x", ELM327_PROTO_AUTOMATIC));
    iface->device->recv(iface->device);
    elm327->protocolRunning = ELM327_PROTO_AUTOMATIC;
    ELM327Device * device = (ELM327Device *)iface->device;
    device->protocol = ELM327_PROTO_AUTOMATIC;
    iface->send(iface, ad_buffer_from_ascii_hex("0100"));
    usleep(SIM_ELM327_ISO_BUS_INIT_SLOW_MS * 1000);
    iface->clear_data(iface);
    iface->recv(iface);
    device->fetch_protocol(device);
    assert(device->protocol != 0);
    iface->unlock(iface);
}
void testNODTCcountonSAEJ1979() {
    SimELM327* elm327 = tf_sim_elm327_new();
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    iface->lock(iface);
    iface->device->send(iface->device, gprintf("atsp %x", ELM327_PROTO_ISO_14230_4_KWP2000_2));
    iface->device->recv(iface->device);
    elm327->protocolRunning = ELM327_PROTO_ISO_14230_4_KWP2000_2;
    ELM327Device * device = (ELM327Device *)iface->device;
    device->protocol = ELM327_PROTO_ISO_14230_4_KWP2000_2;
    iface->send(iface, ad_buffer_from_ascii_hex("03"));
    usleep(SIM_ELM327_ISO_BUS_INIT_SLOW_MS * 1000);
    iface->clear_data(iface);
    iface->recv(iface);
    assert(iface->vehicle->data_buffer->size == 1);
    Buffer * data_buffer = iface->vehicle->data_buffer->list[0];
    assert(1 < data_buffer->size);
    int DTC_count = data_buffer->buffer[1];
    iface->unlock(iface);
    ad_list_DTC * dtcs = saej1979_retrieve_stored_dtcs(iface, null);
    assert(dtcs->size != DTC_count);
}

void testDTCcountonSAEJ1979() {
    SimELM327* elm327 = tf_sim_elm327_new();
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    iface->lock(iface);
    iface->device->send(iface->device, gprintf("atsp %x", ELM327_PROTO_ISO_15765_4_CAN_1));
    iface->device->recv(iface->device);
    elm327->protocolRunning = ELM327_PROTO_ISO_15765_4_CAN_1;
    ELM327Device * device = (ELM327Device *)iface->device;
    device->protocol = ELM327_PROTO_ISO_15765_4_CAN_1;
    iface->send(iface, ad_buffer_from_ascii_hex("03"));
    usleep(SIM_ELM327_ISO_BUS_INIT_SLOW_MS * 1000);
    iface->clear_data(iface);
    iface->recv(iface);
    assert(iface->vehicle->data_buffer->size == 1);
    Buffer * data_buffer = iface->vehicle->data_buffer->list[0];
    assert(1 < data_buffer->size);
    int DTC_count = data_buffer->buffer[1];
    assert((data_buffer->size % 2) == 0);
    assert(((data_buffer->size - 2) / 2) == DTC_count);
    iface->unlock(iface);
    ad_list_DTC * dtcs = saej1979_retrieve_stored_dtcs(iface, null);
    assert(dtcs->size == DTC_count);
}
void testKWP2000LongMessages() {
    SimELM327* elm327 = tf_sim_elm327_new();
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    iface->lock(iface);
    iface->device->send(iface->device, gprintf("atsp %x", ELM327_PROTO_ISO_14230_4_KWP2000_2));
    iface->device->recv(iface->device);
    elm327->protocolRunning = ELM327_PROTO_ISO_14230_4_KWP2000_2;
    ELM327Device * device = (ELM327Device *)iface->device;
    device->protocol = ELM327_PROTO_ISO_14230_4_KWP2000_2;
    iface->send(iface, ad_buffer_from_ascii_hex("01010101010101010101010101"));
    iface->clear_data(iface);
    usleep(SIM_ELM327_ISO_BUS_INIT_SLOW_MS * 1000);
    iface->recv(iface);
    assert(0 < iface->vehicle->data_buffer->size);
    iface->unlock(iface);
}
void testSimELM327_1() {

    SimELM327* elm327 = tf_sim_elm327_new();
    ad_list_SimECU_append(elm327->ecus,sim_ecu_new(0xE9));
    ad_list_SimECU_append(elm327->ecus,sim_ecu_new(0x1A));        
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    iface->lock(iface);
    {
        int sz = 4;
        char cmds[][100] = {"ate0","ATE0","at e0","AT E0"};
        for(int i = 0; i < sz; i++) {
            printf("i=%d cmd=%s\n", i, cmds[i]);
            iface->device->send(iface->device,cmds[i]);
            viface_clear_data(iface);
            assert(iface->device->recv(iface->device) == SERIAL_RESPONSE_OK);
        }
    }
    {
        for(int i = 1; i <= 9; i ++) {
            char *setProto;
            asprintf(&setProto,"atsp %01x", i);
            viface_clear_data(iface);
            iface->device->send(iface->device,setProto);
            iface->device->recv(iface->device);
            ((ELM327Device*)iface->device)->protocol = i;
            free(setProto);
            {
                viface_send_str(iface,"0101");
                viface_clear_data(iface);
                usleep(SIM_ELM327_ISO_BUS_INIT_SLOW_MS * 1000);
                viface_recv(iface);
                assert(iface->vehicle->data_buffer->size == 3);

                viface_clear_data(iface);
                iface->device->send(iface->device,"atsr E9");
                iface->device->recv(iface->device);
                viface_send_str(iface,"0101");
                viface_clear_data(iface);
                viface_recv(iface);
                assert(iface->vehicle->data_buffer->size == 1);        

                viface_clear_data(iface);
                iface->device->send(iface->device,"atar");
                iface->device->recv(iface->device);
                viface_send_str(iface,"0101");
                viface_clear_data(iface);
                viface_recv(iface);
                assert(iface->vehicle->data_buffer->size == 3);
            }
        }
        
        viface_clear_data(iface);    
        iface->device->send(iface->device,"atsp B");
        iface->device->recv(iface->device);
        ((ELM327Device*)iface->device)->protocol = 0xB;    
        {
            viface_send_str(iface,"0101");
            viface_clear_data(iface);
            usleep(SIM_ELM327_ISO_BUS_INIT_SLOW_MS * 1000);
            viface_recv(iface);
            assert(iface->vehicle->data_buffer->size == 3);
            
            viface_clear_data(iface);
            iface->device->send(iface->device,"atsr E9");
            iface->device->recv(iface->device);
            viface_send_str(iface,"0101");
            viface_clear_data(iface);
            viface_recv(iface);
            assert(iface->vehicle->data_buffer->size == 3);        

            viface_clear_data(iface);
            iface->device->send(iface->device,"atar");
            iface->device->recv(iface->device);
            viface_send_str(iface,"0101");
            viface_clear_data(iface);
            viface_recv(iface);
            assert(iface->vehicle->data_buffer->size == 3);
        }   
        {
            viface_clear_data(iface);    
            iface->device->send(iface->device,"atcm FF0");
            iface->device->recv(iface->device);
            viface_clear_data(iface);    
            iface->device->send(iface->device,"atcf 710");
            iface->device->recv(iface->device);        
            viface_send_str(iface,"0101");
            viface_clear_data(iface);
            viface_recv(iface);
            assert(iface->vehicle->data_buffer->size == 1);  
        }
        {
            viface_clear_data(iface);    
            iface->device->send(iface->device,"atcra");
            iface->device->recv(iface->device);
            viface_send_str(iface,"0101");
            viface_clear_data(iface);
            viface_recv(iface);
            assert(iface->vehicle->data_buffer->size == 3);
            viface_clear_data(iface);    
            iface->device->send(iface->device,"atcra 7EX");
            iface->device->recv(iface->device);
            viface_send_str(iface,"0101");
            viface_clear_data(iface);
            viface_recv(iface);
            assert(iface->vehicle->data_buffer->size == 2);
        }        
    }
    iface->unlock(iface);
}
void ensureDisplayWithSpacesIsCorrect() {
    SimELM327* elm327 = tf_sim_elm327_new();       
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    final Serial * serial = iface->device;
    iface->lock(iface);
    assert(elm327_printing_of_spaces(iface->device, true));
    iface->device->send(iface->device, "0100");
    viface_clear_data(iface);
    iface->device->recv(iface->device);
    ad_buffer_ensure_termination(serial->recv_buffer);
    assert(strstr(serial->recv_buffer->buffer, "7E8") != null);
    iface->unlock(iface);
}
void ensureWithoutHeadersDontSendNull() {
    SimELM327* elm327 = tf_sim_elm327_new();       
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    final Serial * serial = iface->device;
    iface->lock(iface);
    elm327_printing_of_spaces(iface->device, true);
    elm_echo(serial, true);
    ad_serial_query_at_command(serial, "h0");
    iface->device->send(iface->device, "0100");
    viface_clear_data(iface);
    iface->device->recv(iface->device);
    ad_buffer_ensure_termination(serial->recv_buffer);
    assert(strstr(serial->recv_buffer->buffer, "null") == null);
    iface->unlock(iface);
}
void ensureReplayCommands() {
    SimELM327* elm327 = tf_sim_elm327_new();       
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    iface->lock(iface);
    viface_clear_data(iface);
    viface_send_str(iface, "0101");
    viface_recv(iface);
    assert(iface->vehicle->data_buffer->size == 1);
    viface_send_str(iface, ""); // does it works when changing the pp value of carriage return ? for the emulator point of view not (to test on the real device)
    viface_recv(iface);
    assert(iface->vehicle->data_buffer->size == 2);
    iface->unlock(iface);
}
void anyCommandShouldReplyUnknown() {
    SimELM327* elm327 = tf_sim_elm327_new();       
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    iface->lock(iface);
    viface_clear_data(iface);
    viface_send_str(iface, "azrer");
    viface_recv(iface);
    Serial * serial = (Serial*)iface->device;
    ad_buffer_ensure_termination(serial->recv_buffer);
    assert(strncmp("?", serial->recv_buffer->buffer, 1) == 0);
    iface->unlock(iface);
}
void incomplete_string_return_after_20_secs() {
    SimELM327* elm327 = tf_sim_elm327_new();       
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    final Serial* serial = (Serial*)iface->device;
    iface->lock(iface);
    ad_buffer_recycle(serial->recv_buffer);
    ad_serial_send_internal(serial, "ati", 3);
    assert(ad_serial_recv(serial) == DEVICE_RECV_NULL);
    usleep(20 + 3);
    assert(ad_serial_recv_internal(serial) > 0);
    assert(strncmp(serial->recv_buffer->buffer, "?", 1) == 0);
    iface->unlock(iface);
}

bool fuzzSimELM327() {
    SimELM327* elm327 = tf_sim_elm327_new();     
    elm327->device_type = SimELM327_DEVICE_TYPE_NETWORK;  
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    iface->lock(iface);
    {
        int sz_rand = 0x0F;
        Buffer * buffer = ad_buffer_new_random(sz_rand);
        viface_send(iface, buffer);
        viface_clear_data(iface);
        ad_buffer_free(buffer);
        viface_recv(iface);
    }
    int fuzz_iterations = 10000000;
    uint64_t t_rate_start = tf_now_ns();
    int rate_count = 0;
    for(int i = 0; i < fuzz_iterations; i ++) {
        printf("\rFuzzing ELM327 %d/%d", i, fuzz_iterations);
        fflush(stdout);
        int sz_rand = rand() % 0x10;
        Buffer * buffer = ad_buffer_new_random(sz_rand);
        viface_send(iface, buffer);
        viface_clear_data(iface);
        ad_buffer_free(buffer);
        viface_recv(iface);
        rate_count++;
        if ((rate_count % 1000) == 0) {
            uint64_t t_now = tf_now_ns();
            double elapsed_s = (double)(t_now - t_rate_start) / 1e9;
            double qps = rate_count / elapsed_s;

            printf("\nrate: %.2f queries/s\n", qps);

            t_rate_start = t_now;
            rate_count = 0;
        }
    }
    printf("\n");
    iface->unlock(iface);
    viface_close(iface);
    return true;
}
static void ensureSerialOK() {
    SimELM327* elm327 = tf_sim_elm327_new();       
    elm327->device_type = SimELM327_DEVICE_TYPE_LOCAL;
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    assert(iface != null);
}
static void ensureNetworkOK() {
    SimELM327* elm327 = tf_sim_elm327_new();       
    elm327->device_type = SimELM327_DEVICE_TYPE_NETWORK;
    sim_elm327_loop_as_daemon(elm327);
    sim_elm327_loop_daemon_wait_ready(elm327);
    final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
    assert(iface != null);
}
static void ensureSerializationOK() {
    SimELM327* elm327 = sim_elm327_new();
    elm327->voltage = 12.0;
    elm327->voltageFactory = 12.0;
    char * json = sim_to_json(elm327);
    SimELM327* elm327_2 = sim_elm327_new();
    elm327_2->voltage = elm327->voltage;
    elm327_2->voltageFactory = elm327->voltageFactory;
    sim_load_from_json(elm327_2, json);
    assert(strcmp(json,
        sim_to_json(elm327_2))
        == 0
    );
}
bool testSimELM327() {
    ensureSerializationOK();
    ensureCanAutoFormattingIsHonoured();
    testAutomaticMode();
    testNODTCcountonSAEJ1979();
    testDTCcountonSAEJ1979();
    testKWP2000LongMessages();
    ensureSerialOK();
    //ensureNetworkOK();
    ensureWithoutHeadersDontSendNull();
    ensureDisplayWithSpacesIsCorrect();
    //incomplete_string_return_after_20_secs();
    anyCommandShouldReplyUnknown();
    ensureReplayCommands();
    {
        log_msg(LOG_INFO, "Random generate gives different values over two different runs");
        SimELM327* elm327 = tf_sim_elm327_new();       
        sim_elm327_loop_as_daemon(elm327);
        sim_elm327_loop_daemon_wait_ready(elm327);
        final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
        final Serial* serial = (Serial*)iface->device;
        iface->lock(iface);
        iface->device->send(iface->device,"0104");
        viface_clear_data(iface);
        iface->device->recv(iface->device);
        Buffer * response = ad_buffer_copy(serial->recv_buffer);
        iface->device->send(iface->device,"0104");
        viface_clear_data(iface);
        iface->device->recv(iface->device);
        assert(ad_buffer_cmp(response, serial->recv_buffer) != 0);
        iface->unlock(iface);
    }
    {
        SimELM327* elm327 = tf_sim_elm327_new();       
        sim_elm327_loop_as_daemon(elm327);
        sim_elm327_loop_daemon_wait_ready(elm327);
        final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
        final Serial* serial = (Serial*)iface->device;
        iface->lock(iface);
        iface->device->send(iface->device,"atcaf0");
        iface->device->recv(iface->device);
        iface->device->send(iface->device,"ath1");
        iface->device->recv(iface->device);
        viface_clear_data(iface);
        iface->device->send(iface->device,"0801020304050607");
        iface->device->recv(iface->device);
        assert(strstr(serial->recv_buffer->buffer, "<DATA ERROR") != null);
        iface->unlock(iface);
    }
    {
        SimELM327* elm327 = tf_sim_elm327_new();       
        sim_elm327_loop_as_daemon(elm327);
        sim_elm327_loop_daemon_wait_ready(elm327);
        final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
        final Serial* serial = (Serial*)iface->device;
        iface->lock(iface);
        viface_clear_data(iface);
        iface->device->send(iface->device,"unknown");
        iface->device->recv(iface->device);
        ad_buffer_dump(serial->recv_buffer);
        assert(strstr(serial->recv_buffer->buffer, "?") != null);
        iface->unlock(iface);
    }
    {
        SimELM327* elm327 = tf_sim_elm327_new();       
        sim_elm327_loop_as_daemon(elm327);
        sim_elm327_loop_daemon_wait_ready(elm327);
        final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
        iface->lock(iface);
        viface_clear_data(iface);
        iface->device->send(iface->device,"atsp 6");
        iface->device->recv(iface->device);
        iface->device->send(iface->device,"ath0");
        iface->device->recv(iface->device);
        viface_clear_data(iface);
        iface->device->send(iface->device,"0902");
        usleep(SIM_ELM327_ISO_BUS_INIT_SLOW_MS * 1000);
        iface->device->recv(iface->device);
        final Serial* serial = (Serial*)iface->device;
        assert(strstr(serial->recv_buffer->buffer, "020") != null);
        assert(strstr(serial->recv_buffer->buffer, "0:") != null);
        assert(strstr(serial->recv_buffer->buffer, "1:") != null);
        assert(strstr(serial->recv_buffer->buffer, "2:") != null);
        assert(strstr(serial->recv_buffer->buffer, "4902") != null);
        iface->unlock(iface);
    }
    {
        SimELM327* elm327 = tf_sim_elm327_new();       
        sim_elm327_loop_as_daemon(elm327);
        sim_elm327_loop_daemon_wait_ready(elm327);
        final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
        iface->lock(iface);
        viface_clear_data(iface);
        iface->device->send(iface->device,"atbrd 12");
        viface_clear_data(iface);
        iface->device->recv(iface->device); // OK
        final Serial* serial = (Serial*)iface->device;
        assert(strstr(serial->recv_buffer->buffer, "OK") != null);
        viface_clear_data(iface);
        iface->device->recv(iface->device); // ATI
        viface_clear_data(iface);
        iface->device->send(iface->device,"\r");
        viface_clear_data(iface);
        iface->device->recv(iface->device); // OK + Prompt
        iface->unlock(iface);
    }
    testSimELM327_1();
    {
        SimELM327* elm327 = tf_sim_elm327_new();       
        sim_elm327_loop_as_daemon(elm327);
        sim_elm327_loop_daemon_wait_ready(elm327);
        final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
        iface->lock(iface);
        viface_clear_data(iface);
        iface->device->send(iface->device,"atcea 12");
        iface->device->recv(iface->device);
        viface_clear_data(iface);
        iface->device->send(iface->device,"ats1");
        iface->device->recv(iface->device);
        viface_send_str(iface,"0101");
        viface_clear_data(iface);
        assert(viface_recv(iface) != VIFACE_RECV_ERROR);
        iface->unlock(iface);
    }
    {
        SimELM327* elm327 = tf_sim_elm327_new();       
        sim_elm327_loop_as_daemon(elm327);
        sim_elm327_loop_daemon_wait_ready(elm327);
        final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
        iface->lock(iface);
        viface_clear_data(iface);
        iface->device->send(iface->device,"atd");
        int recv = iface->device->recv(iface->device);
        printf("recv=%d\n", recv);
        iface->unlock(iface);
    }
    {
        SimELM327* elm327 = tf_sim_elm327_new();       
        sim_elm327_loop_as_daemon(elm327);
        sim_elm327_loop_daemon_wait_ready(elm327);
        final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
        iface->lock(iface);
        viface_clear_data(iface);
        viface_send_str(iface, "0900");
        viface_clear_data(iface);
        viface_recv(iface);
        assert(0 == ad_buffer_cmp(iface->vehicle->data_buffer->list[0], ad_buffer_from_ascii_hex("4900FFFFFFFF")));
        iface->unlock(iface);
    }
    {
        SimELM327* elm327 = tf_sim_elm327_new();       
        sim_elm327_loop_as_daemon(elm327);
        sim_elm327_loop_daemon_wait_ready(elm327);
        final VehicleIFace* iface = tf_ad_serial_open(strdup(elm327->device_location));
        iface->lock(iface);
        viface_clear_data(iface);
        viface_send_str(iface, "0902");
        viface_clear_data(iface);
        viface_recv(iface);
        ad_list_Buffer_dump(iface->vehicle->data_buffer);
        assert(17 < iface->vehicle->data_buffer->list[0]->size);
        iface->unlock(iface);
    }
    return true;
}
