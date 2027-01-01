from __future__ import annotations
import collections.abc
import typing
from . import metadata_errors
from . import detail
__all__: list[str] = ['async_mtx_metadata', 'channel_usage', 'detail', 'dpdk_status', 'errors', 'find', 'get_channel_usage', 'get_connected', 'get_dpdk_status', 'get_rx_channel', 'get_tx_channel', 'gpio_group', 'gpio_pin', 'init', 'init_all', 'metadata_errors', 'mpipe', 'mrx_channel', 'mrx_metadata', 'msdr_control', 'msdr_params', 'msocket_params', 'mtx_channel', 'mtx_metadata', 'open_pipe', 'pipe_init_params', 'release', 'sdr_usage', 'time_tag']
class time_tag:
    """
    Mantis time_tag class. class is split into full seconds and fractional for increased accuracy
    """
    __hash__: typing.ClassVar[None] = None
    def __add__(self, arg0: time_tag) -> time_tag:
        ...
    def __eq__(self, arg0: time_tag) -> bool:
        ...
    def __ge__(self, arg0: time_tag) -> bool:
        ...
    def __gt__(self, arg0: time_tag) -> bool:
        ...
    def __iadd__(self, arg0: time_tag) -> time_tag:
        ...
    @typing.overload
    def __init__(self) -> None:
        ...
    @typing.overload
    def __init__(self, full_secs: typing.SupportsInt | typing.SupportsIndex, frac_secs: typing.SupportsFloat | typing.SupportsIndex) -> None:
        ...
    @typing.overload
    def __init__(self, full_secs: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    def __isub__(self, arg0: time_tag) -> time_tag:
        ...
    def __le__(self, arg0: time_tag) -> bool:
        ...
    def __lt__(self, arg0: time_tag) -> bool:
        ...
    def __ne__(self, arg0: time_tag) -> bool:
        ...
    def __repr__(self) -> str:
        ...
    def __sub__(self, arg0: time_tag) -> time_tag:
        ...
    def get_real_secs(self) -> float:
        ...
    @property
    def frac_secs(self) -> float:
        ...
    @property
    def full_secs(self) -> int:
        ...
class errors:
    """
    Mantis Errors Class, Contains error codes and errno function
    """
    class error_code:
        """
        mantis error codes
        
        Members:
        
          SUCCESS
        
          NO_SDRS_CONNECTED
        
          NO_SDRS_FOUND
        
          INSUFFICIENT_SDRS_FOUND
        
          NO_MATCHING_SDR
        
          INVALID_SDR
        
          INVALID_MCR
        
          INVALID_ARGUMENT
        
          NO_TX_CHANNELS
        
          NO_RX_CHANNELS
        
          INSUFFICIENT_TX_CHANNELS
        
          INSUFFICIENT_RX_CHANNELS
        
          POWER_REF_UNAVAILABLE
        
          SOCKET_CONECTION_FAILURE
        
          TOTAL_SOCKET_SEND_FAILURE
        
          TOTAL_SOCKET_RECV_FAILURE
        
          PARTIAL_SOCKET_SEND_FAILURE
        
          PARTIAL_SOCKET_RECV_FAILURE
        
          FAILED_TO_ACCEPT_CLIENT
        
          FAILED_TO_GET_SOCKET_FD
        
          FAILED_TO_BIND
        
          FAILED_TO_LISTEN
        
          CHANNEL_IN_USE
        
          TIMEOUT
        
          INVALID_TIME_SOURCE
        
          SDR_INIT_FAILURE
        
          INSUFFICIENT_FREE_CHANNELS
        
          SHARED_LO_IN_USE
        
          UNSUPPORTED_CHANNEL_LAYOUT
        
          STREAM_FAILURE
        
          ALREADY_STREAMING
        
          DPDK_UNAVAILABLE
        
          GPIO_UNAVAILABLE
        
          INVALID_GPIO
        
          GPIO_IN_USE
        
          GPIO_NOT_OUTPUT
        
          GPIO_FAILURE
        
          CHANNEL_CLOSED
        """
        ALREADY_STREAMING: typing.ClassVar[errors.error_code]
        CHANNEL_CLOSED: typing.ClassVar[errors.error_code]
        CHANNEL_IN_USE: typing.ClassVar[errors.error_code]
        DPDK_UNAVAILABLE: typing.ClassVar[errors.error_code]
        FAILED_TO_ACCEPT_CLIENT: typing.ClassVar[errors.error_code]
        FAILED_TO_BIND: typing.ClassVar[errors.error_code]
        FAILED_TO_GET_SOCKET_FD: typing.ClassVar[errors.error_code]
        FAILED_TO_LISTEN: typing.ClassVar[errors.error_code]
        GPIO_FAILURE: typing.ClassVar[errors.error_code]
        GPIO_IN_USE: typing.ClassVar[errors.error_code]
        GPIO_NOT_OUTPUT: typing.ClassVar[errors.error_code]
        GPIO_UNAVAILABLE: typing.ClassVar[errors.error_code]
        INSUFFICIENT_FREE_CHANNELS: typing.ClassVar[errors.error_code]
        INSUFFICIENT_RX_CHANNELS: typing.ClassVar[errors.error_code]
        INSUFFICIENT_SDRS_FOUND: typing.ClassVar[errors.error_code]
        INSUFFICIENT_TX_CHANNELS: typing.ClassVar[errors.error_code]
        INVALID_ARGUMENT: typing.ClassVar[errors.error_code]
        INVALID_GPIO: typing.ClassVar[errors.error_code]
        INVALID_MCR: typing.ClassVar[errors.error_code]
        INVALID_SDR: typing.ClassVar[errors.error_code]
        INVALID_TIME_SOURCE: typing.ClassVar[errors.error_code]
        NO_MATCHING_SDR: typing.ClassVar[errors.error_code]
        NO_RX_CHANNELS: typing.ClassVar[errors.error_code]
        NO_SDRS_CONNECTED: typing.ClassVar[errors.error_code]
        NO_SDRS_FOUND: typing.ClassVar[errors.error_code]
        NO_TX_CHANNELS: typing.ClassVar[errors.error_code]
        PARTIAL_SOCKET_RECV_FAILURE: typing.ClassVar[errors.error_code]
        PARTIAL_SOCKET_SEND_FAILURE: typing.ClassVar[errors.error_code]
        POWER_REF_UNAVAILABLE: typing.ClassVar[errors.error_code]
        SDR_INIT_FAILURE: typing.ClassVar[errors.error_code]
        SHARED_LO_IN_USE: typing.ClassVar[errors.error_code]
        SOCKET_CONECTION_FAILURE: typing.ClassVar[errors.error_code]
        STREAM_FAILURE: typing.ClassVar[errors.error_code]
        SUCCESS: typing.ClassVar[errors.error_code]
        TIMEOUT: typing.ClassVar[errors.error_code]
        TOTAL_SOCKET_RECV_FAILURE: typing.ClassVar[errors.error_code]
        TOTAL_SOCKET_SEND_FAILURE: typing.ClassVar[errors.error_code]
        UNSUPPORTED_CHANNEL_LAYOUT: typing.ClassVar[errors.error_code]
        __members__: typing.ClassVar[dict[str, errors.error_code]]
        @typing.overload
        def __eq__(self, other: errors.error_code) -> bool:
            ...
        @typing.overload
        def __eq__(self, other: typing.Any) -> bool:
            ...
        def __getstate__(self) -> int:
            ...
        def __hash__(self) -> int:
            ...
        def __index__(self) -> int:
            ...
        def __init__(self, value: typing.SupportsInt | typing.SupportsIndex) -> None:
            ...
        def __int__(self) -> int:
            ...
        @typing.overload
        def __ne__(self, other: errors.error_code) -> bool:
            ...
        @typing.overload
        def __ne__(self, other: typing.Any) -> bool:
            ...
        def __repr__(self) -> str:
            ...
        def __setstate__(self, state: typing.SupportsInt | typing.SupportsIndex) -> None:
            ...
        def __str__(self) -> str:
            ...
        @property
        def name(self) -> str:
            ...
        @property
        def value(self) -> int:
            ...
    @staticmethod
    def mantis_errno(code: errors.error_code) -> str:
        ...
class msdr_params:
    """
    struct that contains all the parameters needed to find, init, and configure an SDR.
    """
    addr: str
    clock_source: str
    filename: str
    fpga: str
    is_gpio_capable: bool
    master_clock_rate: str
    mgmt_addr: str
    name: str
    product: str
    recv_buff_size: str
    second_addr: str
    send_buff_size: str
    serial: str
    socket_params: msocket_params
    time_source: str
    type: str
    uses_dpdk: bool
    @staticmethod
    def compare(specific: msdr_params, generic: msdr_params) -> bool:
        ...
    @staticmethod
    def from_str(args: str, delimiter: str = ';') -> tuple[errors.error_code, msdr_params]:
        ...
    def __init__(self) -> None:
        ...
    def __repr__(self) -> str:
        ...
    def get_config_args(self) -> str:
        ...
    def get_find_args(self) -> str:
        ...
    @property
    def gpio_pin_num(self) -> int:
        ...
    @gpio_pin_num.setter
    def gpio_pin_num(self, arg0: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    @property
    def is_virtual(self) -> bool:
        ...
    @property
    def rx_channel_count(self) -> int:
        ...
    @rx_channel_count.setter
    def rx_channel_count(self, arg0: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    @property
    def rx_channel_num(self) -> int:
        ...
    @rx_channel_num.setter
    def rx_channel_num(self, arg0: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    @property
    def tx_channel_count(self) -> int:
        ...
    @tx_channel_count.setter
    def tx_channel_count(self, arg0: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    @property
    def tx_channel_num(self) -> int:
        ...
    @tx_channel_num.setter
    def tx_channel_num(self, arg0: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    @property
    def use_dpdk(self) -> str:
        """
        1 or 0 to use DPDK or not, empty to use USE_DPDK of the config. uses_dpdk is the result
        """
    @use_dpdk.setter
    def use_dpdk(self, arg0: str) -> None:
        ...
class dpdk_status:
    """
    whether DPDK can be used, and what is missing if not
    """
    def is_usable(self) -> bool:
        ...
    @property
    def built(self) -> bool:
        """
        mantis was built with DPDK
        """
    @property
    def enabled(self) -> bool:
        """
        USE_DPDK of the config
        """
    @property
    def hugepages_mb(self) -> int:
        """
        memory reserved for DPDK, in MiB
        """
    @property
    def problem(self) -> str:
        """
        what keeps DPDK from working, empty if nothing does
        """
    @property
    def uhd_supported(self) -> bool:
        """
        the installed UHD was built with DPDK
        """
    @property
    def version(self) -> str:
        """
        version of DPDK, empty if not built with it
        """
class msocket_params:
    """
    socket params of virtual SDRs
    """
    host: str
    def __init__(self) -> None:
        ...
    @property
    def port(self) -> int:
        ...
    @port.setter
    def port(self, arg0: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    @property
    def type(self) -> int:
        ...
    @type.setter
    def type(self, arg0: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
class mtx_metadata:
    end_of_burst: bool
    has_time_spec: bool
    start_of_burst: bool
    time_spec: time_tag
    def __init__(self) -> None:
        ...
    def set_time_spec(self, time_spec: time_tag) -> None:
        """
        Sets the transmission time and updates the has_time_spec flag.
        """
    @property
    def eov_positions(self) -> list[int]:
        ...
    @eov_positions.setter
    def eov_positions(self, arg1: collections.abc.Sequence[typing.SupportsInt | typing.SupportsIndex]) -> None:
        ...
    @property
    def timeout(self) -> float | None:
        """
        in seconds, None to use DEFAULT_TIMEOUT of the config.
        """
    @timeout.setter
    def timeout(self, arg0: typing.SupportsFloat | typing.SupportsIndex | None) -> None:
        ...
class async_mtx_metadata:
    code: metadata_errors.async_mtx_metadata_error_codes
    has_time_spec: bool
    time_spec: time_tag
    def __init__(self) -> None:
        ...
    @property
    def channel(self) -> int:
        ...
    @channel.setter
    def channel(self, arg0: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
class mrx_metadata:
    code: metadata_errors.mrx_metadata_error_codes
    end_of_burst: bool
    has_time_spec: bool
    more_fragments: bool
    one_packet: bool
    out_of_sequence: bool
    start_of_burst: bool
    time_spec: time_tag
    def __init__(self) -> None:
        ...
    def get_eov_positions(self) -> list[int]:
        """
        Get EOV positions as a Python list.
        """
    def set_eov_positions(self, positions: collections.abc.Sequence[typing.SupportsInt | typing.SupportsIndex]) -> None:
        """
        Set EOV positions from a Python list.
        """
    def set_time_spec(self, time_spec: time_tag) -> None:
        """
        Sets the desired RX start time.
        """
    @property
    def fragment_offset(self) -> int:
        ...
    @fragment_offset.setter
    def fragment_offset(self, arg0: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    @property
    def timeout(self) -> float | None:
        """
        in seconds, None to use DEFAULT_TIMEOUT of the config. If there is a start time, it counts from there.
        """
    @timeout.setter
    def timeout(self, arg0: typing.SupportsFloat | typing.SupportsIndex | None) -> None:
        ...
class channel_usage:
    """
    what a channel (port) of an SDR is currently used for
    
    Members:
    
      FREE : can be taken
    
      SINGLE : taken on its own
    
      PIPE : part of a pipe
    
      DEAD : only on because the SDR can't work without it, can't be used
    """
    DEAD: typing.ClassVar[channel_usage]
    FREE: typing.ClassVar[channel_usage]
    PIPE: typing.ClassVar[channel_usage]
    SINGLE: typing.ClassVar[channel_usage]
    __members__: typing.ClassVar[dict[str, channel_usage]]
    @typing.overload
    def __eq__(self, other: channel_usage) -> bool:
        ...
    @typing.overload
    def __eq__(self, other: typing.Any) -> bool:
        ...
    def __getstate__(self) -> int:
        ...
    def __hash__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
    def __init__(self, value: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    def __int__(self) -> int:
        ...
    @typing.overload
    def __ne__(self, other: channel_usage) -> bool:
        ...
    @typing.overload
    def __ne__(self, other: typing.Any) -> bool:
        ...
    def __repr__(self) -> str:
        ...
    def __setstate__(self, state: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    def __str__(self) -> str:
        ...
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
class sdr_usage:
    """
    usage of all channels of an SDR, by channel number, and of its GPIO pins
    """
    @property
    def gpio(self) -> list[int]:
        """
        numbers of the GPIO pins that are in use
        """
    @property
    def rx(self) -> list[channel_usage]:
        ...
    @property
    def tx(self) -> list[channel_usage]:
        ...
class gpio_pin:
    """
    a GPIO pin which is in use for as long as something refers to it. It turns back into an input once nothing does, or once the channel it was taken through is closed
    """
    def get_number(self) -> int:
        ...
    def is_valid(self) -> bool:
        ...
    def read(self) -> tuple[errors.error_code, bool]:
        """
        Returns (error_code, level).
        """
    def set_input(self) -> errors.error_code:
        ...
    def set_output(self, level: bool) -> errors.error_code:
        """
        Turn the pin into an output which starts at this level.
        """
    def write(self, level: bool) -> errors.error_code:
        """
        Change the level of an output. GPIO_NOT_OUTPUT if it is an input.
        """
class gpio_group:
    """
    several GPIO pins which belong together, see gpio_pin
    """
    def get_pins(self) -> list[int]:
        """
        Pin numbers, in the order they were asked for.
        """
    def is_valid(self) -> bool:
        ...
    def read(self, num: typing.SupportsInt | typing.SupportsIndex) -> tuple[errors.error_code, bool]:
        """
        Returns (error_code, level).
        """
    def read_all(self) -> tuple[errors.error_code, list[bool]]:
        """
        Returns (error_code, list of levels).
        """
    def set_input(self, num: typing.SupportsInt | typing.SupportsIndex) -> errors.error_code:
        ...
    def set_input_all(self) -> errors.error_code:
        ...
    def set_output(self, num: typing.SupportsInt | typing.SupportsIndex, level: bool) -> errors.error_code:
        ...
    def set_output_all(self, level: bool) -> errors.error_code:
        """
        Turn all pins into outputs which start at this level.
        """
    def write(self, num: typing.SupportsInt | typing.SupportsIndex, level: bool) -> errors.error_code:
        ...
    def write_all(self, level: bool) -> errors.error_code:
        """
        Give all pins the same level, at once.
        """
    def write_levels(self, levels: collections.abc.Sequence[bool]) -> errors.error_code:
        """
        Give every pin a level of its own, at once. In the order of get_pins.
        """
class msdr_control:
    """
    controls what belongs to a whole SDR and not to one of its channels, i.e. GPIO
    """
    def get_gpio(self, num: typing.SupportsInt | typing.SupportsIndex) -> tuple[errors.error_code, gpio_pin]:
        """
        Returns (error_code, gpio_pin).
        """
    def get_gpio_group(self, nums: collections.abc.Sequence[typing.SupportsInt | typing.SupportsIndex]) -> tuple[errors.error_code, gpio_group]:
        """
        Take several pins, or none if one of them can't be. Returns (error_code, gpio_group).
        """
    def get_gpio_pins(self) -> list[int]:
        """
        Numbers of all pins, which don't always start at 0.
        """
    def has_gpio(self) -> bool:
        """
        Whether the SDR has GPIO pins.
        """
class mtx_channel:
    def can_set_power_ref(self) -> bool:
        ...
    def get_channel_num(self) -> int:
        ...
    def get_control(self) -> msdr_control:
        """
        Controls what belongs to the whole SDR, i.e. GPIO. Stops working once the channel is closed.
        """
    def get_freq(self) -> float:
        ...
    def get_gain(self) -> float:
        ...
    def get_params(self) -> msdr_params:
        ...
    def get_power_ref(self) -> tuple[float, errors.error_code]:
        ...
    def get_rate(self) -> float:
        ...
    def get_time_now(self) -> time_tag:
        ...
    def get_usage(self) -> channel_usage:
        """
        what the channel is currently used for
        """
    def get_valid_sample_rates(self) -> list[float]:
        ...
    def has_gpio(self) -> bool:
        """
        Whether the SDR has GPIO pins.
        """
    def healthcheck(self) -> bool:
        ...
    def invalidate(self) -> None:
        ...
    def is_valid(self) -> bool:
        ...
    def recv_async_message(self, message: async_mtx_metadata, timeout: typing.SupportsFloat | typing.SupportsIndex | None = None) -> errors.error_code:
        """
        recv_async_message(message: mantis.async_mtx_metadata, timeout: float | None = None) -> errors.error_code
        
        Returns TIMEOUT if there was no message. Without a timeout (in seconds) DEFAULT_TIMEOUT of the config is used.
        """
    def send(self, buffer: collections.abc.Buffer, metadata: mtx_metadata) -> int:
        """
        send(buffer: buffer, metadata: mantis.mtx_metadata) -> int
        
        Returns number of samples sent.
        """
    def set_clock_source(self, arg0: str) -> None:
        ...
    def set_freq(self, freq: typing.SupportsFloat | typing.SupportsIndex, lo: typing.SupportsFloat | typing.SupportsIndex | None = None) -> float:
        ...
    def set_gain(self, arg0: typing.SupportsFloat | typing.SupportsIndex) -> float:
        ...
    def set_power_ref(self, arg0: typing.SupportsFloat | typing.SupportsIndex) -> tuple[float, errors.error_code]:
        ...
    def set_rate(self, arg0: typing.SupportsFloat | typing.SupportsIndex) -> float:
        ...
    def set_time_source(self, arg0: str) -> None:
        ...
    def sync(self, time_stamp: time_tag) -> errors.error_code:
        ...
class mrx_channel:
    def can_set_power_ref(self) -> bool:
        ...
    def get_channel_num(self) -> int:
        ...
    def get_control(self) -> msdr_control:
        """
        Controls what belongs to the whole SDR, i.e. GPIO. Stops working once the channel is closed.
        """
    def get_freq(self) -> float:
        ...
    def get_gain(self) -> float:
        ...
    def get_params(self) -> msdr_params:
        ...
    def get_power_ref(self) -> tuple[float, errors.error_code]:
        ...
    def get_rate(self) -> float:
        ...
    def get_time_now(self) -> time_tag:
        ...
    def get_usage(self) -> channel_usage:
        """
        what the channel is currently used for
        """
    def get_valid_sample_rates(self) -> list[float]:
        ...
    def has_gpio(self) -> bool:
        """
        Whether the SDR has GPIO pins.
        """
    def healthcheck(self) -> bool:
        ...
    def invalidate(self) -> None:
        ...
    def is_valid(self) -> bool:
        ...
    def receive(self, buffer: collections.abc.Buffer, metadata: mrx_metadata) -> int:
        """
        receive(buffer: buffer, metadata: mantis.mrx_metadata) -> int
        
        Returns number of samples received, errors can be read from metadata.code
        """
    def set_clock_source(self, arg0: str) -> None:
        ...
    def set_freq(self, freq: typing.SupportsFloat | typing.SupportsIndex, lo: typing.SupportsFloat | typing.SupportsIndex | None = None) -> float:
        ...
    def set_gain(self, arg0: typing.SupportsFloat | typing.SupportsIndex) -> float:
        ...
    def set_power_ref(self, arg0: typing.SupportsFloat | typing.SupportsIndex) -> tuple[float, errors.error_code]:
        ...
    def set_rate(self, arg0: typing.SupportsFloat | typing.SupportsIndex) -> float:
        ...
    def set_time_source(self, arg0: str) -> None:
        ...
    def start(self, start_time: time_tag | None = None) -> errors.error_code:
        """
        Receive continuously: from now on no samples are lost between calls to receive.
        """
    def stop(self) -> None:
        """
        Stop receiving continuously, dropping samples which weren't received yet.
        """
    def sync(self, time_stamp: time_tag) -> errors.error_code:
        ...
class pipe_init_params:
    """
    parameters used to open an mpipe
    """
    source_params: msdr_params
    def __init__(self) -> None:
        ...
    @property
    def rx_chan_num(self) -> int:
        ...
    @rx_chan_num.setter
    def rx_chan_num(self, arg0: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    @property
    def rx_channels(self) -> list[int]:
        """
        specific rx channels, instead of rx_chan_num
        """
    @rx_channels.setter
    def rx_channels(self, arg0: collections.abc.Sequence[typing.SupportsInt | typing.SupportsIndex]) -> None:
        ...
    @property
    def tx_chan_num(self) -> int:
        ...
    @tx_chan_num.setter
    def tx_chan_num(self, arg0: typing.SupportsInt | typing.SupportsIndex) -> None:
        ...
    @property
    def tx_channels(self) -> list[int]:
        """
        specific tx channels, instead of tx_chan_num
        """
    @tx_channels.setter
    def tx_channels(self, arg0: collections.abc.Sequence[typing.SupportsInt | typing.SupportsIndex]) -> None:
        ...
class mpipe:
    """
    a group of tx and rx channels of the same SDR, which are streamed together and stay aligned
    """
    def get_control(self) -> msdr_control:
        """
        Controls what belongs to the whole SDR, i.e. GPIO. Stops working once the pipe is closed.
        """
    def get_dead_rx_channels(self) -> list[int]:
        """
        Numbers of rx channels which are only on because the SDR can't work without them.
        """
    def get_dead_tx_channels(self) -> list[int]:
        """
        Numbers of tx channels which are only on because the SDR can't work without them.
        """
    def get_rx_channels(self) -> list[mrx_channel]:
        ...
    def get_tx_channels(self) -> list[mtx_channel]:
        ...
    def has_gpio(self) -> bool:
        """
        Whether the SDR has GPIO pins.
        """
    def is_valid(self) -> bool:
        ...
    def receive(self, buffer: collections.abc.Buffer, metadata: mrx_metadata) -> int:
        """
        Receive into an array of shape (rx channels, samples). Returns number of samples received by each channel.
        """
    def recv_async_message(self, message: async_mtx_metadata, timeout: typing.SupportsFloat | typing.SupportsIndex | None = None) -> errors.error_code:
        """
        Returns TIMEOUT if there was no message. Without a timeout (in seconds) DEFAULT_TIMEOUT of the config is used.
        """
    def send(self, buffer: collections.abc.Buffer, metadata: mtx_metadata) -> int:
        """
        Send an array of shape (tx channels, samples). Returns number of samples sent by each channel.
        """
    def set_rx_freq(self, freq: typing.SupportsFloat | typing.SupportsIndex, lo: typing.SupportsFloat | typing.SupportsIndex | None = None) -> list[float]:
        """
        Returns actual freq of each channel.
        """
    def set_rx_gain(self, gain: typing.SupportsFloat | typing.SupportsIndex) -> list[float]:
        """
        Returns actual gain of each channel.
        """
    def set_rx_rate(self, rate: typing.SupportsFloat | typing.SupportsIndex) -> list[float]:
        """
        Returns actual rate of each channel.
        """
    def set_tx_freq(self, freq: typing.SupportsFloat | typing.SupportsIndex, lo: typing.SupportsFloat | typing.SupportsIndex | None = None) -> list[float]:
        """
        Returns actual freq of each channel.
        """
    def set_tx_gain(self, gain: typing.SupportsFloat | typing.SupportsIndex) -> list[float]:
        """
        Returns actual gain of each channel.
        """
    def set_tx_rate(self, rate: typing.SupportsFloat | typing.SupportsIndex) -> list[float]:
        """
        Returns actual rate of each channel.
        """
    def start(self, start_time: time_tag | None = None) -> errors.error_code:
        """
        Receive continuously: from now on no samples are lost between calls to receive.
        """
    def stop(self) -> None:
        """
        Stop receiving continuously, dropping samples which weren't received yet.
        """
def find(params: msdr_params) -> list[msdr_params]:
    """
    Returns a list of devices found on the machine.
    """
def get_channel_usage(msdr_params: msdr_params) -> tuple[errors.error_code, sdr_usage]:
    """
    Returns (error_code, sdr_usage) of the first matching SDR.
    """
def get_connected() -> list[msdr_params]:
    """
    Returns a list of params of devices currently being managed by mantis.
    """
def get_dpdk_status() -> dpdk_status:
    """
    Returns whether DPDK is enabled and can be used. Doesn't start it.
    """
def get_rx_channel(msdr_params: msdr_params, channel_num: typing.SupportsInt | typing.SupportsIndex) -> tuple[errors.error_code, mrx_channel]:
    """
    Returns (error_code, mrx_channel) for the requested SDR and channel.
    """
def get_tx_channel(msdr_params: msdr_params, channel_num: typing.SupportsInt | typing.SupportsIndex) -> tuple[errors.error_code, mtx_channel]:
    """
    Returns (error_code, mtx_channel) for the requested SDR and channel.
    """
def init(num: typing.SupportsInt | typing.SupportsIndex, msdr_params: msdr_params) -> errors.error_code:
    """
    Connect and initialize a requested number of SDRs.
    """
def init_all(msdr_params: msdr_params) -> errors.error_code:
    """
    Initialize all supported SDRs connected to the system.
    """
def open_pipe(init_params: pipe_init_params) -> tuple[errors.error_code, mpipe]:
    """
    Returns (error_code, mpipe) of channels which all belong to the same SDR.
    """
def release(msdr_params: msdr_params) -> errors.error_code:
    """
    Stop managing all matching SDRs, so that they can be found again. Their channels must not be in use.
    """
__version__: str = '0.1.0'
