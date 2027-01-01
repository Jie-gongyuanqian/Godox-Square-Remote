export const isSerialSupported = () => typeof navigator.serial?.requestPort === "function" &&
  !/Android|iPhone|iPad/i.test(navigator.userAgent);
export const preloadSerialSupport = () => {};
