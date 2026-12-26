/**
 * Payload types of the Tulospalvelu live API.
 * See live-mqtt/MQTT-API.md — these mirror it field for field.
 */

export type CompetitorStatus =
  | 'REGISTERED'
  | 'FINISHED'
  | 'DNS'
  | 'DNF'
  | 'DSQ'
  | 'NOT_COMPETING';

export interface EventInfo {
  eventId: string;
  name: string;
  discipline: string;
  stage: number;
  eventDate: string;
  timezone: string;
  apiVersion: string;
  generatedAt: number;
}

export interface OnlineStatus {
  online: boolean;
  connectedToTimingSystem: boolean;
  since: number;
}

export interface ControlInfo {
  order: number;
  code: number | null;
  distanceKm: number | null;
  isPublic: boolean;
}

export interface ClassInfo {
  classId: string;
  competitors: number;
  controls: ControlInfo[];
}

export interface Split {
  /** 0 = finish, 1..N = intermediate point in course order. */
  order: number;
  code: number | null;
  timeMs: number;
  position: number | null;
  timeOfDay: number | null;
  behindLeaderMs: number | null;
}

export interface Competitor {
  kilpno: number;
  classId: string;
  firstName: string;
  lastName: string;
  club: string;
  clubShort: string;
  status: CompetitorStatus;
  startTime: number | null;
  finishTime: number | null;
  totalTimeMs: number | null;
  position: number | null;
  behindLeaderMs: number | null;
  splits: Split[];
  updatedAt: number;
  seq: number;
}

export interface Passing {
  eventId: string;
  /** 'start' | 'finish' | '1'..'N' */
  control: string;
  order: number;
  code: number | null;
  kilpno: number;
  classId: string;
  firstName: string;
  lastName: string;
  club: string;
  timeMs: number | null;
  timeOfDay: number | null;
  position: number | null;
  behindLeaderMs: number | null;
  leaderKilpno: number | null;
  receivedAt: number;
  seq: number;
}

export const FINISH_ORDER = 0;

/**
 * Timing points to offer for a class, as the union of what the class metadata
 * declares and what has actually been seen in competitors' splits.
 *
 * <p>Metadata alone is not enough: `<Intermediaries>` in KilpSrj.xml is often
 * left empty even when the finish crew records intermediate times, and a point
 * added mid-event would otherwise be invisible until the class topic is
 * republished. Returns intermediates in course order, finish last.
 */
export function availableOrders(
  controls: ControlInfo[],
  competitors: Iterable<Competitor>,
): number[] {
  const orders = new Set<number>([FINISH_ORDER]);
  for (const c of controls) orders.add(c.order);
  for (const c of competitors) for (const s of c.splits) orders.add(s.order);
  return [...orders].sort((a, b) =>
    a === FINISH_ORDER ? 1 : b === FINISH_ORDER ? -1 : a - b);
}

/** Label for a timing point order, as shown in the UI. */
export function controlLabel(order: number): string {
  if (order === FINISH_ORDER) return 'Maali';
  if (order === -1) return 'Lähtö';
  return `Väliaika ${order}`;
}
