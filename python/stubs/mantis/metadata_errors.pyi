"""
Mantis hardware metadata error codes and utilities
"""
from __future__ import annotations
import typing
__all__: list[str] = ['async_mtx_metadata_error_codes', 'mantis_errno', 'mrx_metadata_error_codes']
class async_mtx_metadata_error_codes:
    """
    Members:
    
      BURST_ACK
    
      UNDERFLOW
    
      SEQ_ERROR
    
      LATE
    
      UNDERFLOW_IN_PACKET
    
      SEQ_ERROR_IN_BURST
    
      USER_PAYLOAD
    """
    BURST_ACK: typing.ClassVar[async_mtx_metadata_error_codes]
    LATE: typing.ClassVar[async_mtx_metadata_error_codes]
    SEQ_ERROR: typing.ClassVar[async_mtx_metadata_error_codes]
    SEQ_ERROR_IN_BURST: typing.ClassVar[async_mtx_metadata_error_codes]
    UNDERFLOW: typing.ClassVar[async_mtx_metadata_error_codes]
    UNDERFLOW_IN_PACKET: typing.ClassVar[async_mtx_metadata_error_codes]
    USER_PAYLOAD: typing.ClassVar[async_mtx_metadata_error_codes]
    __members__: typing.ClassVar[dict[str, async_mtx_metadata_error_codes]]
    @typing.overload
    def __eq__(self, other: async_mtx_metadata_error_codes) -> bool:
        ...
    @typing.overload
    def __eq__(self, other: typing.Any) -> bool:
        ...
    @typing.overload
    def __ge__(self, other: async_mtx_metadata_error_codes) -> bool:
        ...
    @typing.overload
    def __ge__(self, other: typing.Any) -> None:
        ...
    def __getstate__(self) -> int:
        ...
    @typing.overload
    def __gt__(self, other: async_mtx_metadata_error_codes) -> bool:
        ...
    @typing.overload
    def __gt__(self, other: typing.Any) -> None:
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
    def __le__(self, other: async_mtx_metadata_error_codes) -> bool:
        ...
    @typing.overload
    def __le__(self, other: typing.Any) -> None:
        ...
    @typing.overload
    def __lt__(self, other: async_mtx_metadata_error_codes) -> bool:
        ...
    @typing.overload
    def __lt__(self, other: typing.Any) -> None:
        ...
    @typing.overload
    def __ne__(self, other: async_mtx_metadata_error_codes) -> bool:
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
class mrx_metadata_error_codes:
    """
    Members:
    
      NO_ERROR
    
      TIMEOUT
    
      LATE
    
      BROKEN_CHAIN
    
      OVERFLOW
    
      ALIGNMENT
    
      BAD_PACKET
    """
    ALIGNMENT: typing.ClassVar[mrx_metadata_error_codes]
    BAD_PACKET: typing.ClassVar[mrx_metadata_error_codes]
    BROKEN_CHAIN: typing.ClassVar[mrx_metadata_error_codes]
    LATE: typing.ClassVar[mrx_metadata_error_codes]
    NO_ERROR: typing.ClassVar[mrx_metadata_error_codes]
    OVERFLOW: typing.ClassVar[mrx_metadata_error_codes]
    TIMEOUT: typing.ClassVar[mrx_metadata_error_codes]
    __members__: typing.ClassVar[dict[str, mrx_metadata_error_codes]]
    @typing.overload
    def __eq__(self, other: mrx_metadata_error_codes) -> bool:
        ...
    @typing.overload
    def __eq__(self, other: typing.Any) -> bool:
        ...
    @typing.overload
    def __ge__(self, other: mrx_metadata_error_codes) -> bool:
        ...
    @typing.overload
    def __ge__(self, other: typing.Any) -> None:
        ...
    def __getstate__(self) -> int:
        ...
    @typing.overload
    def __gt__(self, other: mrx_metadata_error_codes) -> bool:
        ...
    @typing.overload
    def __gt__(self, other: typing.Any) -> None:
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
    def __le__(self, other: mrx_metadata_error_codes) -> bool:
        ...
    @typing.overload
    def __le__(self, other: typing.Any) -> None:
        ...
    @typing.overload
    def __lt__(self, other: mrx_metadata_error_codes) -> bool:
        ...
    @typing.overload
    def __lt__(self, other: typing.Any) -> None:
        ...
    @typing.overload
    def __ne__(self, other: mrx_metadata_error_codes) -> bool:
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
@typing.overload
def mantis_errno(arg0: async_mtx_metadata_error_codes) -> str:
    """
    Get detailed error message for an async_mtx_metadata_error_code.
    """
@typing.overload
def mantis_errno(arg0: mrx_metadata_error_codes) -> str:
    """
    Get detailed error message for an mrx_metadata_error_code.
    """
